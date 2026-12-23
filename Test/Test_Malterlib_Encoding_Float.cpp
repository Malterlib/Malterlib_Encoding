// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/EJson>
#include <Mib/Encoding/Json>
#include <Mib/Encoding/Yaml>
#include <Mib/Test/Exception>

#include <stdlib.h>

#include "Test_Malterlib_Encoding_YamlRandom.h"

namespace
{
	using namespace NMib;
	using namespace NMib::NEncoding;
	using namespace NMib::NEncoding::NTestYaml;
	using namespace NMib::NStr;

	struct CIntegersAsFloat : public NYaml::CParseContext
	{
		static constexpr bool mc_bOutOfRangeIntegersAsFloat = true;
	};

	struct CJsonIntegersAsFloat : public NJson::CParseContext
	{
		static constexpr bool mc_bOutOfRangeIntegersAsFloat = true;
	};

	struct CHardNumber
	{
		ch8 const *m_pDigits;
		int32 m_Exponent;
	};

	// Multiplying these 19-digit significands by the high word of the cached power leaves all bits set in the low word.
	// Even a small correction from the remaining bits can carry into the high word.
	constexpr CHardNumber gc_HardNumbers[] =
		{
			{"9495784171365944765", -329}
			, {"9734559530549076843", -224}
			, {"9313446463250210747", -188}
			, {"9266852287701459753", -169}
			, {"9797296344114496101", -160}
			, {"9801065208877838037", -156}
			, {"9342708520487353745", -130}
			, {"9782740569521650461", -121}
			, {"9847830601098862761", -115}
			, {"9283354611594685709", -89}
			, {"9280786500547668979", -67}
			, {"9586467486297153595", -46}
			, {"9792353653691471313", 270}
			, {"9854224025956197963", 276}
			, {"9724429689633648307", 292}
		}
	;

	struct CFloat_Tests : public NTest::CTest
	{
		void f_DoTests();

	private:
		static uint64 fsp_ParseBits(CStr const &_Text);
		static uint64 fsp_ExpectedBits(CStr const &_Text);
		static void fsp_ExpectText(CStr const &_Text);
	};

	uint64 CFloat_Tests::fsp_ParseBits(CStr const &_Text)
	{
		fp64 Value = fp64::fs_SNan();
		fg_StrDecimalToFloat(_Text.f_GetStr(), _Text.f_GetStr() + _Text.f_GetLen(), Value);

		return fg_BitCast<uint64>(Value);
	}

	uint64 CFloat_Tests::fsp_ExpectedBits(CStr const &_Text)
	{
		return fg_BitCast<uint64>(strtod(_Text.f_GetStr(), nullptr));
	}

	void CFloat_Tests::fsp_ExpectText(CStr const &_Text)
	{
		DMibTestPath(_Text);
		uint64 Expected = fsp_ExpectedBits(_Text);

		DMibExpect(fsp_ParseBits(_Text), ==, Expected);
		DMibExpect(fg_BitCast<uint64>(CJsonOrdered::fs_FromStringJson5(_Text.f_StartsWith("-") ? _Text : "+" + _Text).f_Float()), ==, Expected);

		if (fg_BitCast<fp64>(Expected).f_IsInfinity())
		{
			DMibExpectExceptionType(CJsonSorted::fs_FromString(_Text), CExceptionParse);
			DMibExpectExceptionType(CEJsonSorted::fs_FromString(_Text), CExceptionParse);
		}
		else
		{
			DMibExpect(fg_BitCast<uint64>(CJsonSorted::fs_FromString(_Text).f_Float()), ==, Expected);
			DMibExpect(fg_BitCast<uint64>(CEJsonSorted::fs_FromString(_Text).f_Float()), ==, Expected);
		}

		DMibExpect(fg_BitCast<uint64>(CJsonSorted::fs_FromStringYaml(_Text).f_Float()), ==, Expected);
		DMibExpect(fg_BitCast<uint64>(CJsonSorted::fs_FromStringYaml("!!float " + _Text).f_Float()), ==, Expected);
		DMibExpect(fg_BitCast<uint64>(CEJsonOrdered::fs_FromStringYaml(_Text).f_Float()), ==, Expected);
	}

	void CFloat_Tests::f_DoTests()
	{
		DMibTestSuite("HardNumbers")
		{
			for (auto &Number : gc_HardNumbers)
			{
				fsp_ExpectText("{}e{}"_f << Number.m_pDigits << Number.m_Exponent);
				fsp_ExpectText("-{}e{}"_f << Number.m_pDigits << Number.m_Exponent);

				// Digits beyond the first 19 can still affect rounding.
				fsp_ExpectText("{}.000000000000000000001e{}"_f << Number.m_pDigits << Number.m_Exponent);
				fsp_ExpectText("{}5e{}"_f << Number.m_pDigits << Number.m_Exponent - 1);

				if (Number.m_Exponent < 0)
					continue;

				DMibTestPath("Integer {}e{}"_f << Number.m_pDigits << Number.m_Exponent);
				CStr Integer = Number.m_pDigits;
				for (int32 iZero = 0; iZero < Number.m_Exponent; ++iZero)
					Integer += "0";

				if (!fg_BitCast<fp64>(fsp_ExpectedBits(Integer)).f_IsInfinity())
					DMibExpect(fg_BitCast<uint64>(CJsonSorted::fs_FromString<CJsonIntegersAsFloat>(Integer).f_Float()), ==, fsp_ExpectedBits(Integer));

				DMibExpect(fg_BitCast<uint64>(CJsonSorted::fs_FromStringYaml<CIntegersAsFloat>(Integer).f_Float()), ==, fsp_ExpectedBits(Integer));
			}
		};

		DMibTestSuite("RandomNumbers")
		{
			CRandomSequence Random(1);
			umint nFailed = 0;
			auto fCheck = [&](CStr const &_Text)
				{
					uint64 Expected = fsp_ExpectedBits(_Text);
					bool bInfinity = fg_BitCast<fp64>(Expected).f_IsInfinity();
					uint64 Json = fg_BitCast<uint64>((bInfinity ? CJsonSorted::fs_FromStringJson5(_Text) : CJsonSorted::fs_FromString(_Text)).f_Float());
					uint64 Yaml = fg_BitCast<uint64>(CJsonSorted::fs_FromStringYaml(_Text).f_Float());
					if (fsp_ParseBits(_Text) == Expected && Json == Expected && Yaml == Expected)
						return;

					if (++nFailed <= 5)
					{
						DMibTestPath(_Text);
						DMibExpect(fsp_ParseBits(_Text), ==, Expected);
						DMibExpect(Json, ==, Expected);
						DMibExpect(Yaml, ==, Expected);
					}
				}
			;

			for (int32 Exponent = -365; Exponent <= 315; ++Exponent)
			{
				for (umint iNumber = 0; iNumber < 200; ++iNumber)
				{
					// Force the high bit on alternate samples to exercise 19-digit inputs that need no left shift.
					uint64 Digits = constant_uint64(1'000'000'000'000'000'000) + Random.f_Next() % constant_uint64(9'000'000'000'000'000'000);
					if (iNumber % 2)
						Digits = constant_uint64(9'223'372'036'854'775'808) + Random.f_Next() % constant_uint64(776'627'963'145'224'192);

					fCheck("{}e{}"_f << Digits << Exponent);
					fCheck("{}{}e{}"_f << Digits << Random.f_Next() << Exponent);
				}
			}

			// Odd integers in this range lie halfway between adjacent fp64 values. The last decimal digit places a sample on either side.
			for (umint iNumber = 0; iNumber < 20000; ++iNumber)
			{
				uint64 Halfway = ((constant_uint64(1) << 52) | (Random.f_Next() >> 12)) * 2 + 1;
				fCheck("{}.0"_f << Halfway);
				fCheck("{}.0000000000000000000000000000000000000001"_f << Halfway);
				fCheck("{}.9999999999999999999999999999999999999999"_f << (Halfway - 1));
			}

			DMibExpect(nFailed, ==, 0);
		};

		DMibTestSuite("HighPrecisionText")
		{
			CRandomSequence Random(2);
			umint nFailed = 0;
			for (umint iNumber = 0; iNumber < 200000; ++iNumber)
			{
				uint64 Bits = Random.f_Next();
				if (((Bits >> 52) & 0x7ff) == 0x7ff)
					continue;

				CJsonSorted Value = fg_BitCast<fp64>(Bits);
				auto Json = Value.f_ToString(nullptr, EJsonDialectFlag_HighPrecisionFloat);
				auto Yaml = Value.f_ToStringYaml("  ", EJsonDialectFlag_HighPrecisionFloat).f_Trim();
				if (Yaml != Json || fsp_ExpectedBits(Yaml) != Bits || fg_BitCast<uint64>(CJsonSorted::fs_FromStringYaml(Yaml).f_Float()) != Bits)
					++nFailed;
			}

			DMibExpect(nFailed, ==, 0);
		};
	}

	DMibTestRegister(CFloat_Tests, Malterlib::Encoding);
}
