// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "Malterlib_Encoding_Json.h"
#include "Malterlib_Encoding_Json_Parse.h"

#include <Mib/String/ToFloat>

namespace NMib::NEncoding::NJson
{
	void CParseContext::f_ThrowErrors(NContainer::TCVector<NStr::CParseError> const &_Errors) const
	{
		NStr::CStr Description = NStr::CParseError::fs_ToString(_Errors);

		if (Description.f_IsEmpty())
			Description = "JSON Parse error";

		DMibErrorParse(Description, _Errors);
	}

	inline_always_lto void CDiscardCommentSink::f_Reset()
	{
	}

	inline_always_lto void CDiscardCommentSink::f_AppendVerbatim(uch8 const *_pStart, uch8 const *_pEnd)
	{
	}

	inline_always_lto void CDiscardCommentSink::f_AppendComment(uch8 const *_pStart, uch8 const *_pEnd, bool _bIsBlock)
	{
	}

	inline_always_lto void CDiscardCommentSink::f_AppendChar(ch8 _Char)
	{
	}

	// Accepts a validated decimal integer with an optional sign. Returns false if its magnitude exceeds uint64.
	bool fg_TryParseJsonDecimalMagnitude(uch8 const *_pStart, uch8 const *_pEnd, uint64 &o_Magnitude) noexcept
	{
		auto pParse = _pStart;
		if (*pParse == '+' || *pParse == '-')
			++pParse;

		uint64 Value = 0;
		while (pParse != _pEnd)
		{
			uint64 Digit = uint64(*pParse - '0');
			if (Value > (TCLimitsInt<uint64>::mc_Max - Digit) / 10)
				return false;

			Value = Value * 10 + Digit;
			++pParse;
		}

		o_Magnitude = Value;
		return true;
	}

	// Rounds _Significand * 2^_Exponent and any bits below it to the nearest fp64, with ties to even. A rounded magnitude of 2^1024 or greater yields infinity.
	// _bNonZeroBelow marks nonzero bits below _Significand and requires _Significand to have more than 53 bits.
	// Integer arithmetic keeps the result independent of the floating-point environment and avoids floating-point traps.
	fp64 fg_JsonIntegerSignificandToFloat(uint64 _Significand, bool _bNonZeroBelow, uint64 _Exponent) noexcept
	{
		constexpr int32 c_MantissaBits = 52;
		constexpr uint64 c_ExponentBias = 1023;
		constexpr uint64 c_MantissaMask = (uint64(1) << c_MantissaBits) - 1;

		if (_Significand == 0)
			return fp64::fs_Zero();

		int32 HighestBit = fg_GetHighestBitSetNoZero(_Significand);
		uint64 Exponent = _Exponent + uint64(HighestBit);
		uint64 Mantissa = 0;
		if (HighestBit > c_MantissaBits)
		{
			int32 Shift = HighestBit - c_MantissaBits;
			uint64 Dropped = _Significand & ((uint64(1) << Shift) - 1);
			uint64 Half = uint64(1) << (Shift - 1);
			Mantissa = _Significand >> Shift;
			if (Dropped > Half || (Dropped == Half && (_bNonZeroBelow || (Mantissa & 1))))
			{
				++Mantissa;
				if (Mantissa >> (c_MantissaBits + 1))
				{
					Mantissa >>= 1;
					++Exponent;
				}
			}
		}
		else
			Mantissa = _Significand << (c_MantissaBits - HighestBit);

		if (Exponent > c_ExponentBias)
			return fp64::fs_Inf();

		return fg_BitCast<fp64>(((Exponent + c_ExponentBias) << c_MantissaBits) | (Mantissa & c_MantissaMask));
	}

	namespace
	{
		// Accumulates the digits in little-endian words, multiplying by 10 raised to each chunk's digit count before adding the chunk.
		// The multiplier fits in one word, and products use a type twice the word's width.
		template <typename tf_CWord, typename tf_CDoubleWord, umint tf_nChunkDigits>
		fp64 fg_JsonDecimalDigitsToFloat(uch8 const *_pParse, uch8 const *_pEnd) noexcept
		{
			constexpr umint c_WordBits = sizeof(tf_CWord) * 8;

			// A magnitude that needs more words is 2^1024 or more and rounds to infinity
			constexpr umint c_MaxWords = 1024 / c_WordBits;
			tf_CWord Words[c_MaxWords];
			umint nWords = 0;

			auto pParse = _pParse;
			while (pParse != _pEnd)
			{
				tf_CWord Chunk = 0;
				tf_CWord Scale = 1;
				for (umint iDigit = 0; iDigit < tf_nChunkDigits && pParse != _pEnd; ++iDigit, ++pParse)
				{
					Chunk = Chunk * 10 + tf_CWord(*pParse - '0');
					Scale *= 10;
				}

				tf_CWord Carry = Chunk;
				for (umint iWord = 0; iWord < nWords; ++iWord)
				{
					tf_CDoubleWord Product = tf_CDoubleWord(Words[iWord]) * Scale + Carry;
					Words[iWord] = tf_CWord(Product);
					Carry = tf_CWord(Product >> c_WordBits);
				}

				if (Carry)
				{
					if (nWords == c_MaxWords)
						return fp64::fs_Inf();

					Words[nWords++] = Carry;
				}
			}

			if (nWords == 0)
				return fp64::fs_Zero();

			umint iTop = nWords - 1;
			DMibFastCheck(Words[iTop] != 0); // A word is only added for a carry that isn't zero
			DMibAnalyzerAssume(Words[iTop] != 0);
			uint64 nBits = uint64(iTop) * c_WordBits + uint64(fg_GetHighestBitSetNoZero(Words[iTop])) + 1;

			if (nBits <= 64)
			{
				uint64 Value = 0;
				for (umint iWord = 0; iWord <= iTop; ++iWord)
					Value |= uint64(Words[iWord]) << (iWord * c_WordBits);

				return fg_JsonIntegerSignificandToFloat(Value, false, 0);
			}

			// The top 64 bits as the significand, and whether any bit below them is set
			uint64 Shift = nBits - 64;
			umint iLowest = umint(Shift / c_WordBits);
			umint LowestOffset = umint(Shift % c_WordBits);

			uint64 Significand = uint64(Words[iLowest]) >> LowestOffset;
			for (umint iWord = iLowest + 1; iWord <= iTop; ++iWord)
			{
				umint Position = (iWord - iLowest) * c_WordBits - LowestOffset;
				if (Position < 64)
					Significand |= uint64(Words[iWord]) << Position;
			}

			bool bNonZeroBelow = LowestOffset && (Words[iLowest] & ((tf_CWord(1) << LowestOffset) - 1)) != 0;
			for (umint iWord = 0; iWord < iLowest && !bNonZeroBelow; ++iWord)
				bNonZeroBelow = Words[iWord] != 0;

			return fg_JsonIntegerSignificandToFloat(Significand, bNonZeroBelow, Shift);
		}
	}

	// Returns the nearest fp64 magnitude of the decimal digits after an optional sign, with ties to even and infinity on overflow.
	fp64 fg_JsonDecimalMagnitudeToFloat(uch8 const *_pStart, uch8 const *_pEnd) noexcept
	{
		auto pParse = _pStart;
		if (*pParse == '+' || *pParse == '-')
			++pParse;

		// Where uint128 is emulated, 32-bit words keep the products native
#ifdef DMibPCanDo_uint128
		return fg_JsonDecimalDigitsToFloat<uint64, uint128, 19>(pParse, _pEnd);
#else
		return fg_JsonDecimalDigitsToFloat<uint32, uint64, 9>(pParse, _pEnd);
#endif
	}

	// Returns the nearest fp64 of a validated decimal number with an optional sign, fraction and exponent, with ties to even. A magnitude above the
	// range of fp64 yields infinity and one below it zero, and text that isn't a decimal number a signaling NaN.
	// Rounds under the current rounding mode, so only the default round-to-nearest mode, which Malterlib runs with, gives the nearest fp64.
	fp64 fg_JsonDecimalToFloat(uch8 const *_pStart, uch8 const *_pEnd) noexcept
	{
		fp64 Value;
		if (!NStr::fg_StrDecimalToFloat(_pStart, _pEnd, Value))
			return fp64::fs_SNan();

		return Value;
	}
}
