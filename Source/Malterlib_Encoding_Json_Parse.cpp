// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "Malterlib_Encoding_Json.h"
#include "Malterlib_Encoding_Json_Parse.h"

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
}
