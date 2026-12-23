// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename tf_CStr, typename tf_CUInt>
	inline void fg_AppendYamlUnsigned(tf_CStr &o_String, tf_CUInt _Value)
	{
		ch8 Buffer[32];
		auto pWrite = Buffer + sizeof(Buffer) - 1;
		*pWrite = 0;

		do
		{
			*--pWrite = ch8('0' + (_Value % 10));
			_Value /= 10;
		}
		while (_Value);

		o_String.f_AddString(pWrite, Buffer + sizeof(Buffer) - 1 - pWrite);
	}

	template <typename tf_CStr, typename tf_CUInt>
	inline void fg_AppendYamlZeroPaddedUnsigned(tf_CStr &o_String, tf_CUInt _Value, umint _Width)
	{
		ch8 Buffer[32];
		auto pWrite = Buffer + _Width;
		*pWrite = 0;

		for (umint iDigit = 0; iDigit < _Width; ++iDigit)
		{
			*--pWrite = ch8('0' + (_Value % 10));
			_Value /= 10;
		}

		if (_Value)
			fg_AppendYamlUnsigned(o_String, _Value);

		o_String.f_AddString(pWrite, Buffer + _Width - pWrite);
	}

	constexpr umint gc_YamlExactDecimals = 19; // Sufficient to distinguish adjacent CTime fractions

	inline void fg_TrimYamlDecimals(uint64 &o_Decimals, umint &o_nDigits)
	{
		while (o_nDigits && o_Decimals % 10 == 0)
		{
			o_Decimals /= 10;
			--o_nDigits;
		}
	}

	// For fewer than 19 digits, whole milliseconds must match EJSON $date conversion, which can differ from rounding to the nearest CTime tick.
	// All 19 digits request ordinary rounding even for a decimal ending in zeros. _Below carries the contribution of later digits.
	inline uint64 fg_YamlFractionFromDecimals(uint64 _Decimals, umint _nDigits, uint64 _Below = 0)
	{
		if (_nDigits < gc_YamlExactDecimals)
			fg_TrimYamlDecimals(_Decimals, _nDigits);

		constexpr uint64 c_Dividend = NTime::NPrivate::CConst::mc_FractionDividend;

		uint64 Divisor = 1;
		for (umint iDigit = 0; iDigit < _nDigits; ++iDigit)
			Divisor *= 10;

		if (_nDigits <= 3)
			return NTime::CTimeConvert::fs_FromUnixMilliseconds(_Decimals * (1000 / Divisor)).f_GetFractionInt();

		return uint64((uint128(_Decimals) * uint128(c_Dividend) + uint128(_Below) + uint128(Divisor / 2)) / uint128(Divisor));
	}

	// The rounded fraction can equal mc_FractionDividend. The caller must carry that second into the timestamp.
	inline uint64 fg_ParseYamlFraction(ch8 const *_pStart, ch8 const *_pEnd)
	{
		umint nDigits = _pEnd - _pStart;
		auto fDecimals = [&](umint _iStart, umint _nDecimals)
			{
				uint64 Decimals = 0;
				for (umint iDigit = _iStart; iDigit < _iStart + _nDecimals; ++iDigit)
					Decimals = Decimals * 10 + (iDigit < nDigits ? uint64(_pStart[iDigit] - '0') : 0);

				return Decimals;
			}
		;

		// Work from the least significant group. Each division keeps the carry needed by the next group, with rounding deferred to the first group.
		uint64 Below = 0;
		for (umint iGroup = nDigits ? (nDigits - 1) / gc_YamlExactDecimals : 0; iGroup; --iGroup)
		{
			uint128 Fractions = uint128(fDecimals(iGroup * gc_YamlExactDecimals, gc_YamlExactDecimals)) * uint128(NTime::NPrivate::CConst::mc_FractionDividend);
			Below = uint64((Fractions + uint128(Below)) / uint128(uint64(10'000'000'000'000'000'000u)));
		}

		umint nFirst = fg_Min(nDigits, gc_YamlExactDecimals);

		return fg_YamlFractionFromDecimals(fDecimals(0, nFirst), nFirst, Below);
	}

	// Try nanosecond precision first. Keep all 19 digits if trimming zeros would select the millisecond conversion and change the time.
	template <typename tf_CStr>
	inline void fg_FormatYamlTimestamp(tf_CStr &o_String, NTime::CTime const &_Time)
	{
		constexpr uint64 c_Dividend = NTime::NPrivate::CConst::mc_FractionDividend;

		uint64 Fraction = _Time.f_GetFractionInt();
		auto fDecimals = [&](uint64 _Scale)
			{
				return fg_Min(uint64((uint128(Fraction) * uint128(_Scale) + uint128(c_Dividend / 2)) / uint128(c_Dividend)), _Scale - 1);
			}
		;

		umint nDigits = 9;
		uint64 Decimals = fDecimals(1'000'000'000);
		fg_TrimYamlDecimals(Decimals, nDigits);
		if (fg_YamlFractionFromDecimals(Decimals, nDigits) != Fraction)
		{
			uint64 ExactDecimals = fDecimals(uint64(10'000'000'000'000'000'000u));
			Decimals = ExactDecimals;
			nDigits = gc_YamlExactDecimals;
			fg_TrimYamlDecimals(Decimals, nDigits);
			if (fg_YamlFractionFromDecimals(Decimals, nDigits) != Fraction)
			{
				Decimals = ExactDecimals;
				nDigits = gc_YamlExactDecimals;
			}
		}

		auto DateTime = NTime::CTimeConvert(_Time).f_ExtractDateTime();

		if (DateTime.m_Year < 0)
			o_String += '-';
		fg_AppendYamlZeroPaddedUnsigned(o_String, uint64(DateTime.m_Year < 0 ? -DateTime.m_Year : DateTime.m_Year), 4);
		o_String += '-';
		fg_AppendYamlZeroPaddedUnsigned(o_String, DateTime.m_Month, 2);
		o_String += '-';
		fg_AppendYamlZeroPaddedUnsigned(o_String, DateTime.m_DayOfMonth, 2);
		o_String += 'T';
		fg_AppendYamlZeroPaddedUnsigned(o_String, DateTime.m_Hour, 2);
		o_String += ':';
		fg_AppendYamlZeroPaddedUnsigned(o_String, DateTime.m_Minute, 2);
		o_String += ':';
		fg_AppendYamlZeroPaddedUnsigned(o_String, DateTime.m_Second, 2);

		if (nDigits)
		{
			o_String += '.';
			fg_AppendYamlZeroPaddedUnsigned(o_String, Decimals, nDigits);
		}

		o_String += 'Z';
	}
}

namespace NMib::NEncoding
{
	// Accept negative years and years longer than four digits to cover the range written by fg_FormatYamlTimestamp.
	inline NTime::CTime fg_ParseYamlTimestamp(NStr::CStr const &_String)
	{
		using namespace NYaml;

		auto Text = _String.f_Trim();
		auto pParse = Text.f_GetStr();
		int64 Year = 0;
		int64 Month = 0;
		int64 Day = 0;
		int64 Hour = 0;
		int64 Minute = 0;
		int64 Second = 0;
		uint64 Fraction = 0;
		int64 OffsetSign = 1;
		int64 OffsetHour = 0;
		int64 OffsetMinute = 0;

		bool bNegativeYear = *pParse == '-';
		if (bNegativeYear)
			++pParse;

		if (!fg_YamlParseVariableDigits(pParse, 4, 12, Year) || *pParse++ != '-')
			DMibError("Invalid YAML timestamp date");

		auto pMonth = pParse;
		if (!fg_YamlParseVariableDigits(pParse, 1, 2, Month) || *pParse++ != '-' || !fg_YamlParseVariableDigits(pParse, 1, 2, Day))
			DMibError("Invalid YAML timestamp date");

		// A date without a time requires two digits each for the month and day.
		if (!*pParse && pParse - pMonth != 5)
			DMibError("Invalid YAML timestamp date");

		if (bNegativeYear)
			Year = -Year;

		if (Month < 1 || Month > 12 || Day < 1 || Day > NTime::CTimeConvert::fs_GetDaysInMonth(Year, Month - 1))
			DMibError("Invalid month or day in YAML timestamp");

		if (Year < NTime::NPrivate::CConst::mc_StartOfTimeYear || Year > NTime::NPrivate::CConst::mc_MaxYear)
			DMibError("YAML timestamp outside the range of CTime");

		// Shift by one Gregorian cycle so applying the UTC offset and rounding cannot overflow near either end of the CTime range.
		// Check the adjusted seconds before undoing the shift.
		auto fCreateTime = [&]
			{
				using CConst = NTime::NPrivate::CConst;
				constexpr uint64 c_CycleSeconds = uint64(400 * 365 + 97) * CConst::mc_SecondsInDay;

				bool bShiftForward = Year < 0;
				uint64 Seconds = NTime::CTimeConvert::fs_CreateTime(Year + (bShiftForward ? 400 : -400), Month, Day, Hour, Minute, Second).f_GetSeconds();
				Seconds -= uint64(OffsetSign * (OffsetHour * 60 + OffsetMinute) * 60);
				Seconds += Fraction / CConst::mc_FractionDividend;

				if (bShiftForward ? Seconds < c_CycleSeconds : Seconds > CConst::mc_EndOfTime - c_CycleSeconds)
					DMibError("YAML timestamp outside the range of CTime");

				return NTime::CTime::fs_Create(bShiftForward ? Seconds - c_CycleSeconds : Seconds + c_CycleSeconds, Fraction % CConst::mc_FractionDividend);
			}
		;

		if (!*pParse)
			return fCreateTime();

		if (*pParse == 'T' || *pParse == 't')
			++pParse;
		else if (*pParse == ' ' || *pParse == '\t')
		{
			while (*pParse == ' ' || *pParse == '\t')
				++pParse;
		}
		else
			DMibError("Invalid YAML timestamp date/time separator");

		if (!fg_YamlParseVariableDigits(pParse, 1, 2, Hour) || *pParse++ != ':' || !fg_YamlParseNDigits(pParse, 2, Minute) || *pParse++ != ':' || !fg_YamlParseNDigits(pParse, 2, Second))
			DMibError("Invalid YAML timestamp time");

		if (Hour > 23 || Minute > 59 || Second > 59)
			DMibError("Invalid hour, minute or second in YAML timestamp");

		if (*pParse == '.')
		{
			++pParse;

			auto pDecimals = pParse;
			while (*pParse >= '0' && *pParse <= '9')
				++pParse;

			Fraction = fg_ParseYamlFraction(pDecimals, pParse);
		}

		while (*pParse == ' ' || *pParse == '\t')
			++pParse;

		if (*pParse == 'Z' || *pParse == 'z')
			++pParse;
		else if (*pParse == '+' || *pParse == '-')
		{
			OffsetSign = *pParse == '+' ? 1 : -1;
			++pParse;

			if (!fg_YamlParseVariableDigits(pParse, 1, 2, OffsetHour))
				DMibError("Invalid YAML timestamp timezone hour");

			if (OffsetHour > 23)
				DMibError("YAML timestamp timezone hour out of range");

			if (*pParse == ':')
			{
				++pParse;

				if (!fg_YamlParseNDigits(pParse, 2, OffsetMinute))
					DMibError("Invalid YAML timestamp timezone minute");

				if (OffsetMinute > 59)
					DMibError("YAML timestamp timezone minute out of range");
			}
		}

		if (*pParse)
			DMibError("Unexpected trailing characters after YAML timestamp");

		return fCreateTime();
	}

	inline NStr::CStr fg_FormatYamlTimestamp(NTime::CTime const &_Time)
	{
		NStr::CStr Return;
		NStr::CStr::CAppender Appender(Return);
		NYaml::fg_FormatYamlTimestamp(Appender, _Time);
		return Return;
	}
}
