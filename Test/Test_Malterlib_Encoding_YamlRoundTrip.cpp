// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/Yaml>
#include <Mib/Encoding/EJson>
#include <Mib/Test/Exception>

#include "Test_Malterlib_Encoding_YamlRandom.h"

namespace
{
	using namespace NMib;
	using namespace NMib::NContainer;
	using namespace NMib::NEncoding;
	using namespace NMib::NEncoding::NTestYaml;
	using namespace NMib::NStr;

	constexpr EJsonDialectFlag gc_Flags = EJsonDialectFlag_HighPrecisionFloat | EJsonDialectFlag_AllowUndefined;

	constexpr ch8 const *gc_Texts[] =
		{
			""
			, " "
			, "a"
			, "name"
			, "a b"
			, " a"
			, "a "
			, "\ta"
			, "a\t"
			, "\n"
			, "\n\n"
			, "a\n"
			, "a\n\n"
			, "a\nb"
			, "a\n b"
			, " a\nb"
			, "a\n\nb\n"
			, "\na"
			, "a\r"
			, "a\r\nb"
			, "\t\n"
			, "a \nb"
			, "a\n\tb\n"
			, "$date"
			, "$binary"
			, "$type"
			, "$value"
			, "$escape"
			, "$"
			, "$other"
			, "null"
			, "Null"
			, "NULL"
			, "nULL"
			, "~"
			, "true"
			, "True"
			, "TRUE"
			, "false"
			, "False"
			, "FALSE"
			, "yes"
			, "no"
			, "on"
			, "0"
			, "1"
			, "-1"
			, "+1"
			, "007"
			, "1."
			, ".5"
			, "-.5"
			, "+.5"
			, "1.5"
			, "1e3"
			, "1E+3"
			, "1e"
			, "."
			, "-"
			, "+"
			, ".."
			, ".e3"
			, "1_000"
			, "0x1F"
			, "0o17"
			, "0x"
			, "0xZZ"
			, "0X1F"
			, "-0x1F"
			, "99999999999999999999"
			, "0xFFFFFFFFFFFFFFFFFF"
			, ".inf"
			, "-.INF"
			, "+.Inf"
			, ".nan"
			, ".NaN"
			, "+.nan"
			, "2024-01-15T12:00:00Z"
			, "2024-01-15"
			, "- a"
			, "-a"
			, "? a"
			, "?a"
			, ": a"
			, ":a"
			, "a:"
			, "a: b"
			, "a:b"
			, "a :b"
			, "#"
			, "# a"
			, "a #b"
			, "a# b"
			, "a,b"
			, "a, b"
			, ","
			, "["
			, "]"
			, "{"
			, "}"
			, "[a]"
			, "{a: b}"
			, "a]"
			, "a}"
			, "&a"
			, "*a"
			, "!a"
			, "!!str"
			, "!<a>"
			, "|"
			, ">"
			, "|-"
			, "%TAG"
			, "@a"
			, "`a"
			, "'"
			, "''"
			, "'a'"
			, "\""
			, "\"a\""
			, "a'b"
			, "a\"b"
			, "\\"
			, "\\n"
			, "="
			, "<<"
			, "a\\"
			, "---"
			, "--- a"
			, "---a"
			, "..."
			, "... a"
			, "a\n---\nb"
			, "a\n...\n"
			, "a\n# b"
			, "a\n#b\n"
			, "\x01"
			, "\x1b"
			, "\x7f"
			, "\xc2\x80"
			, "\xc2\x85"
			, "\xc2\xa0"
			, "\xe2\x80\xa8"
			, "\xef\xbb\xbf"
			, "\xef\xbf\xbe"
			, "\xc3\xa5"
			, "\xf0\x9f\x98\x80"
			, "a\xef\xbb\xbf"
			, "\x80"
			, "\xc3"
			, "\xed\xa0\x80"
			, "\xed\x95\x9c\xea\xb8\x80"
		}
	;

	constexpr ch8 const *gc_TypeNames[] =
		{
			"t"
			, "Thing"
			, "a b"
			, "a,b"
			, "a%2c"
			, "%"
			, "!"
			, "!x"
			, "x:y"
			, "!x:y"
			, "tag:example.com,2000:t"
			, "tag:yaml.org,2002:foo"
			, "0"
			, "null"
			, "[a]"
			, "{"
			, "\xc3\xa5"
			, "a\nb"
			, "&a"
			, "#"
			, "'"
		}
	;

	struct CYamlRoundTrip_Tests : public NTest::CTest
	{
		void f_DoTests();

	private:
		static CStr fsp_Text(CRandomSequence &o_Random);
		template <typename tf_CJson>
		static void fsp_SetScalar(tf_CJson &o_Value, CRandomSequence &o_Random);
		template <typename tf_CJson>
		static void fsp_SetPayload(tf_CJson &o_Value, CRandomSequence &o_Random, umint _Depth);
		template <typename tf_CJson>
		static void fsp_SetValue(tf_CJson &o_Value, CRandomSequence &o_Random, umint _Depth);
		template <typename tf_CJson>
		static void fsp_SetMetadata(tf_CJson &o_Value, CRandomSequence &o_Random);
		template <typename tf_CJson>
		static bool fsp_ExpectRead(CStr const &_Description, CStr const &_Text, ch8 const *_pBlockSeparator, tf_CJson const &_Expected);
		template <typename tf_CEJson>
		static bool fsp_ExpectReadJson(CStr const &_Description, tf_CEJson const &_Value);
		template <typename tf_CJson>
		void fp_TestValues(CStr const &_Description);
	};

	CStr CYamlRoundTrip_Tests::fsp_Text(CRandomSequence &o_Random)
	{
		constexpr umint c_nTexts = sizeof(gc_Texts) / sizeof(gc_Texts[0]);

		CStr Text = gc_Texts[o_Random.f_Below(c_nTexts)];
		switch (o_Random.f_Below(16))
		{
		case 0: Text += gc_Texts[o_Random.f_Below(c_nTexts)]; break;
		case 1: Text = Text + " " + gc_Texts[o_Random.f_Below(c_nTexts)]; break;
		case 2:
			for (umint iLine = 0; iLine < 2; ++iLine)
			{
				Text += "\n";
				Text += gc_Texts[o_Random.f_Below(c_nTexts)];
			}
			break;
		case 3:
			if (o_Random.f_Below(16) == 0)
			{
				for (umint iCharacter = 0; iCharacter < 1100; ++iCharacter)
					Text += "x";
			}
			break;
		default: break;
		}

		return Text;
	}

	template <typename tf_CJson>
	void CYamlRoundTrip_Tests::fsp_SetScalar(tf_CJson &o_Value, CRandomSequence &o_Random)
	{
		switch (o_Random.f_Below(8))
		{
		case 0: o_Value = nullptr; break;
		case 1: o_Value = o_Random.f_Below(2) == 0; break;
		case 2: o_Value = int64(o_Random.f_Next() >> o_Random.f_Below(64)); break;
		case 3: o_Value = -int64(o_Random.f_Next() >> (1 + o_Random.f_Below(63))); break;
		case 4:
			{
				uint64 Bits = o_Random.f_Next();
				if ((Bits >> 52 & 0x7ff) == 0x7ff || o_Random.f_Below(2))
					o_Value = fp64(int64(Bits >> 40)) / fp64(1 << o_Random.f_Below(20));
				else
					o_Value = fg_BitCast<fp64>(Bits);
			}
			break;
		case 5: o_Value = o_Random.f_Below(2) ? fp64::fs_Inf() : -fp64::fs_Inf(); break;
		default: o_Value = fsp_Text(o_Random); break;
		}
	}

	// Include literal JSON objects whose keys resemble EJSON type markers.
	template <typename tf_CJson>
	void CYamlRoundTrip_Tests::fsp_SetPayload(tf_CJson &o_Value, CRandomSequence &o_Random, umint _Depth)
	{
		switch (_Depth ? o_Random.f_Below(12) : 0)
		{
		case 1: o_Value["$date"] = int64(o_Random.f_Next() >> (24 + o_Random.f_Below(40))); break;
		case 2: o_Value["$binary"] = fg_Base64Encode(fsp_Text(o_Random)); break;
		case 3:
			o_Value["$type"] = gc_TypeNames[o_Random.f_Below(sizeof(gc_TypeNames) / sizeof(gc_TypeNames[0]))];
			if (o_Random.f_Below(16))
				fsp_SetPayload(o_Value["$value"], o_Random, _Depth - 1);
			else
				o_Value["$value"];

			break;
		case 4: fsp_SetPayload(o_Value["$escape"], o_Random, _Depth - 1); break;
		case 5: fsp_SetScalar(o_Value["$date"], o_Random); break;
		case 6: fsp_SetScalar(o_Value["$binary"], o_Random); break;
		case 7:
			fsp_SetPayload(o_Value["$value"], o_Random, _Depth - 1);
			fsp_SetScalar(o_Value["$type"], o_Random);

			break;
		case 8:
			o_Value = EJsonType_Array;
			for (umint nValues = o_Random.f_Below(4); nValues; --nValues)
				fsp_SetPayload(o_Value.f_Insert(), o_Random, _Depth - 1);

			break;
		case 9:
			o_Value = EJsonType_Object;
			for (umint nValues = o_Random.f_Below(4); nValues; --nValues)
			{
				tf_CJson Value;
				if (o_Random.f_Below(32))
					fsp_SetPayload(Value, o_Random, _Depth - 1);

				o_Value[fsp_Text(o_Random)] = Value;
			}

			break;
		default: fsp_SetScalar(o_Value, o_Random); break;
		}
	}

	// Edits can leave a tag or style that no longer matches the value.
	template <typename tf_CJson>
	void CYamlRoundTrip_Tests::fsp_SetMetadata(tf_CJson &o_Value, CRandomSequence &o_Random)
	{
		constexpr ch8 const *c_CoreTags[] = {"str", "int", "float", "bool", "null", "seq", "map", "binary", "timestamp", "foo"};

		auto Yaml = o_Value.f_Yaml();
		switch (o_Random.f_Below(16))
		{
		case 0:
		case 1:
			{
				CStr Name = c_CoreTags[o_Random.f_Below(sizeof(c_CoreTags) / sizeof(c_CoreTags[0]))];
				Yaml.f_SetTag("!!", fg_TempCopy(Name), "tag:yaml.org,2002:" + Name);
			}
			break;
		case 2: Yaml.f_SetTag("!", "t", "!t"); break;
		case 3: Yaml.f_SetTag("!", "", "!"); break;
		default: break;
		}

		if (o_Random.f_Below(4) == 0)
			Yaml.f_SetScalarStyle(EYamlScalarStyle(o_Random.f_Below(umint(EYamlScalarStyle_Folded) + 1)));

		if (o_Random.f_Below(4) == 0)
			Yaml.f_SetNodeStyle(EYamlNodeStyle(o_Random.f_Below(umint(EYamlNodeStyle_Flow) + 1)));

		if (o_Random.f_Below(8) == 0)
			Yaml.f_SetChompIndicator("+-x"[o_Random.f_Below(4)]);

		if (o_Random.f_Below(8) == 0)
			Yaml.f_SetBlockIndentHint(smint(o_Random.f_Below(16)) - 3);
	}

	template <typename tf_CJson>
	void CYamlRoundTrip_Tests::fsp_SetValue(tf_CJson &o_Value, CRandomSequence &o_Random, umint _Depth)
	{
		umint Kind = o_Random.f_Below(_Depth >= 3 ? 6 : 12);
		if (_Depth && Kind < 4)
		{
			o_Value = Kind < 2 ? EJsonType_Object : EJsonType_Array;
			for (umint nValues = o_Random.f_Below(5); nValues; --nValues)
			{
				tf_CJson Value;
				if (o_Random.f_Below(32))
				{
					fsp_SetValue(Value, o_Random, _Depth - 1);
					if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
						fsp_SetMetadata(Value, o_Random);
				}

				if (Kind < 2)
					o_Value[fsp_Text(o_Random)] = Value;
				else
					o_Value.f_Insert(Value);
			}

			if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			{
				if (o_Value.f_IsObject())
				{
					for (auto &Member : o_Value.f_Object().f_OrderedIterator())
					{
						switch (o_Random.f_Below(16))
						{
						case 0: Member.f_KeyYaml().f_SetTag("!", "t", "!t"); break;
						case 1: Member.f_KeyYaml().f_SetTag("!!", "str", "tag:yaml.org,2002:str"); break;
						case 2: Member.f_KeyYaml().f_SetTag("!", "", "!"); break;
						case 3:
							{
								constexpr ch8 const *c_Names[] = {"int", "float", "bool", "null", "seq", "map", "binary", "timestamp"};
								CStr Name = c_Names[o_Random.f_Below(8)];
								Member.f_KeyYaml().f_SetTag("!!", fg_TempCopy(Name), "tag:yaml.org,2002:" + Name);
							}
							break;
						default: break;
						}
					}
				}
			}

			return;
		}

		if constexpr
		(
			requires
			{
				o_Value.f_UserType();
			}
		)
		{
			switch (Kind)
			{
			case 4:
			case 5:
				o_Value.f_UserType().m_Type = gc_TypeNames[o_Random.f_Below(sizeof(gc_TypeNames) / sizeof(gc_TypeNames[0]))];
				fsp_SetPayload(o_Value.f_UserType().m_Value, o_Random, 3);

				return;
			case 6:
				if (o_Random.f_Below(8) == 0)
					o_Value.f_Date() = NTime::CTime();
				else
				{
					NTime::CTime Time = NTime::CTimeConvert::fs_FromUnixMilliseconds(o_Random.f_Next() >> (20 + o_Random.f_Below(44)));
					if (o_Random.f_Below(4) == 0)
					{
						Time.f_SetSeconds(o_Random.f_Next() >> (6 + o_Random.f_Below(58)));
						Time.f_SetFractionInt(o_Random.f_Next() % NTime::NPrivate::CConst::mc_FractionDividend);
						if (o_Random.f_Below(4) == 0)
							Time.f_SetSeconds(NTime::CTime::fs_EndOfTime().f_GetSeconds() - Time.f_GetSeconds());
						else if (o_Random.f_Below(16) == 0)
							Time = o_Random.f_Below(2) ? NTime::CTime::fs_EndOfTime() : NTime::CTime::fs_StartOfTime();
					}
					else if (o_Random.f_Below(3) == 0)
					{
						// Sample neighboring CTime ticks where rounding can differ from EJSON millisecond conversion.
						constexpr uint64 c_Dividend = NTime::NPrivate::CConst::mc_FractionDividend;
						uint64 Milliseconds = 1 + o_Random.f_Below(999);
						Time.f_SetFractionInt(c_Dividend / 1000 * Milliseconds + c_Dividend % 1000 * Milliseconds / 1000 + o_Random.f_Below(3));
					}

					o_Value.f_Date() = Time;
				}

				return;
			case 7:
				o_Value.f_Binary().f_SetLen(o_Random.f_Below(40));
				for (auto &Byte : o_Value.f_Binary())
					Byte = uint8(o_Random.f_Next());

				return;
			default: break;
			}
		}

		fsp_SetScalar(o_Value, o_Random);
	}

	// A null separator selects flow-only parsing. Only plain JSON without recorded styles is also checked with the block-only parser,
	// since recorded collections and EJSON payloads can use flow style within a block document.
	template <typename tf_CJson>
	bool CYamlRoundTrip_Tests::fsp_ExpectRead(CStr const &_Description, CStr const &_Text, ch8 const *_pBlockSeparator, tf_CJson const &_Expected)
	{
		tf_CJson Value;
		CStr Error;
		CStr Text;
		bool bFlowOnly = !_pBlockSeparator;
		try
		{
			Value = bFlowOnly ? tf_CJson::fs_FromStringYamlFlow(_Text, {}, gc_Flags) : tf_CJson::fs_FromStringYaml(_Text, {}, gc_Flags);
			Text = bFlowOnly ? Value.f_ToStringYamlFlow(nullptr, gc_Flags) : Value.f_ToStringYaml(_pBlockSeparator, gc_Flags);

			constexpr bool c_bPlainJson = !tf_CJson::mc_bPreserveYamlMetadata && !requires
				{
					Value.f_UserType();
				}
			;
			if (c_bPlainJson && !bFlowOnly && Value == _Expected && Text == _Text)
			{
				Value = tf_CJson::fs_FromStringYamlBlock(_Text, {}, gc_Flags);
				Text = Value.f_ToStringYaml(_pBlockSeparator, gc_Flags);
			}
		}
		catch (NException::CException const &_Exception)
		{
			Error = _Exception.f_GetErrorStr();
		}

		if (Error.f_IsEmpty() && Value == _Expected && Text == _Text)
			return true;

		DMibTestPath(_Description);
		DMibExpect(Error, ==, "")(_Text);
		DMibExpect(Value, ==, _Expected)(_Text);
		DMibExpect(Text, ==, _Text);

		return false;
	}

	// Compare the JSON representations because $date preserves only whole milliseconds.
	template <typename tf_CEJson>
	bool CYamlRoundTrip_Tests::fsp_ExpectReadJson(CStr const &_Description, tf_CEJson const &_Value)
	{
		constexpr EJsonDialectFlag c_Flags = gc_Flags | EJsonDialectFlag_AllowInvalidFloat;

		CStr Text = _Value.f_ToString(nullptr, c_Flags);
		tf_CEJson Value;
		CStr Error;
		try
		{
			Value = tf_CEJson::fs_FromString(Text, {}, c_Flags);
		}
		catch (NException::CException const &_Exception)
		{
			Error = _Exception.f_GetErrorStr();
		}

		if (Error.f_IsEmpty() && Value.f_ToJson() == _Value.f_ToJson() && Value.f_ToString(nullptr, c_Flags) == Text)
			return true;

		DMibTestPath(_Description);
		DMibExpect(Error, ==, "")(Text);
		DMibExpect(Value.f_ToJson(), ==, _Value.f_ToJson())(Text);
		DMibExpect(Value.f_ToString(nullptr, c_Flags), ==, Text);

		return false;
	}

	template <typename tf_CJson>
	void CYamlRoundTrip_Tests::fp_TestValues(CStr const &_Description)
	{
		DMibTestPath(_Description);

		CRandomSequence Random(1);
		umint nFailed = 0;
		for (umint iValue = 0; iValue < 10000 && nFailed < 5; ++iValue)
		{
			tf_CJson Value;
			fsp_SetValue(Value, Random, 4);

			if constexpr
			(
				requires
				{
					Value.f_UserType();
				}
			)
			{
				nFailed += !fsp_ExpectReadJson("Json {}"_f << iValue, Value);
			}

			constexpr ch8 const *c_Separators[] = {"  ", " ", "    ", "            "};
			auto pSeparator = c_Separators[iValue % 4];
			nFailed += !fsp_ExpectRead("Block {}"_f << iValue, Value.f_ToStringYaml(pSeparator, gc_Flags), pSeparator, Value);
			nFailed += !fsp_ExpectRead("Flow {}"_f << iValue, Value.f_ToStringYamlFlow(nullptr, gc_Flags), nullptr, Value);
		}

		DMibExpect(nFailed, ==, 0);
	}

	void CYamlRoundTrip_Tests::f_DoTests()
	{
		DMibTestSuite("RandomValues")
		{
			fp_TestValues<CJsonSorted>("Sorted");
			fp_TestValues<CJsonOrdered>("Ordered");
			fp_TestValues<CEJsonSorted>("ESorted");
			fp_TestValues<CEJsonOrdered>("EOrdered");
			fp_TestValues<CJsonOrderedYaml>("OrderedYaml");
			fp_TestValues<CEJsonOrderedYaml>("EOrderedYaml");
			fp_TestValues<CEJsonSortedYaml>("ESortedYaml");
		};
	}

	DMibTestRegister(CYamlRoundTrip_Tests, Malterlib::Encoding);
}
