// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/Yaml>
#include <Mib/File/ExeFS>
#include <Mib/File/VirtualFSs/MalterlibFS>
#include <Mib/Test/Exception>

#include "Test_Malterlib_Encoding_YamlRandom.h"

namespace
{
	using namespace NMib;
	using namespace NMib::NContainer;
	using namespace NMib::NEncoding;
	using namespace NMib::NEncoding::NTestYaml;
	using namespace NMib::NFile;
	using namespace NMib::NStr;

	struct CSkippedCase
	{
		ch8 const *m_pCase = nullptr;
		ch8 const *m_pError = nullptr;
	};

	constexpr ch8 const *gc_pMultiDocument = "Expected end of input after one YAML document";
	constexpr ch8 const *gc_pComplexKey = "complex YAML keys not supported";
	constexpr ch8 const *gc_pNonStringKey = "YAML mapping key must be a string";

	// These valid inputs require features outside the single-document, string-key model. Each must produce the specified error.
	constexpr CSkippedCase gc_SkippedCases[] =
		{
			{"35KP", gc_pMultiDocument}
			, {"5TYM", gc_pMultiDocument}
			, {"6WLZ", gc_pMultiDocument}
			, {"6XDY", gc_pMultiDocument}
			, {"6ZKB", gc_pMultiDocument}
			, {"9DXL", gc_pMultiDocument}
			, {"9KAX", gc_pMultiDocument}
			, {"9WXW", gc_pMultiDocument}
			, {"JHB9", gc_pMultiDocument}
			, {"KSS4", gc_pMultiDocument}
			, {"L383", gc_pMultiDocument}
			, {"PUW8", gc_pMultiDocument}
			, {"RZT7", gc_pMultiDocument}
			, {"U9NS", gc_pMultiDocument}
			, {"UT92", gc_pMultiDocument}
			, {"W4TN", gc_pMultiDocument}
			, {"4FJ6", gc_pComplexKey}
			, {"6BFJ", "This looks like a flow collection used as a key. Only string keys are supported"}
			, {"6PBE", gc_pComplexKey}
			, {"9MMW", gc_pComplexKey}
			, {"KK5P", gc_pComplexKey}
			, {"LX3P", gc_pComplexKey}
			, {"M2N8/01", gc_pComplexKey}
			, {"M5DY", gc_pComplexKey}
			, {"Q9WF", gc_pComplexKey}
			, {"RZP5", gc_pComplexKey}
			, {"SBG9", gc_pComplexKey}
			, {"V9D5", gc_pComplexKey}
			, {"X38W", gc_pComplexKey}
			, {"XW4D", gc_pComplexKey}
			, {"2JQS", gc_pNonStringKey}
			, {"6M2F", gc_pNonStringKey}
			, {"CFD4", gc_pNonStringKey}
			, {"DFF7", gc_pNonStringKey}
			, {"FH7J", gc_pNonStringKey}
			, {"FRK4", gc_pNonStringKey}
			, {"M2N8/00", gc_pNonStringKey}
			, {"NHX8", gc_pNonStringKey}
			, {"NKF9", gc_pNonStringKey}
			, {"PW8X", gc_pNonStringKey}
			, {"S3PD", gc_pNonStringKey}
			, {"SM9W/01", gc_pNonStringKey}
			, {"UKK6/00", gc_pNonStringKey}

			// Without a start marker, the second document appears as unexpected trailing text.
			, {"7Z25", "Unexpected character after YAML document"}
			, {"M7A3", "Unexpected character after YAML document"}
		}
	;

	struct CCaseValue
	{
		ch8 const *m_pCase = nullptr;
		ch8 const *m_pJson = nullptr;
	};

	// Supply expected values for supported cases that have no in.json.
	constexpr CCaseValue gc_CaseValues[] =
		{
			{"4ABK", "{\"unquoted\": \"separate\", \"http://foo.com\": null, \"omitted value\": null}"}
			, {"UKK6/02", "\"\""}
		}
	;

	constexpr ch8 const *gc_Fragments[] =
		{
			" "
			, "  "
			, "\n"
			, "\n "
			, "\n  "
			, "\t"
			, ":"
			, ": "
			, "- "
			, "? "
			, "#"
			, " #~c-one-two~\n"
			, "\n#~c-one-two~\n"
			, "\n  #~c-one-two~\n"
			, ","
			, "["
			, "]"
			, "{"
			, "}"
			, "'"
			, "\""
			, "&a "
			, "*a"
			, "!!str "
			, "! "
			, "!t "
			, "|\n"
			, ">\n"
			, "|-\n"
			, ">+\n"
			, "|2\n"
			, "x"
			, "1"
			, "null"
			, "\n---\n"
			, "\n...\n"
			, "\\"
			, "\r\n"
			, "- - "
			, "? - "
			, "%"
			, "a: b"
			, "[a: b]"
			, "{a}"
			, "0x1F"
			, "\t#~c-one-two~\n"
			, " \t"
			, "\r"
			, "\x01"
			, "\xC2\x80"
			, "\xED\xA0\x80"
			, "\xEA\xB8\x80"
			, "\n \t"
			, "!a%2Cb "
			, "!<!!> "
			, "%TAG ! x\n---\n"
			, "!e!"
			, "0xFFFFFFFFFFFFFFFFF"
			, "!!int "
			, "!!binary "
			, "!!timestamp "
			, "2024-01-15"
			, "{$date: 5}"
			, "{$type: t, $value: 1}"
			, "$escape: "
			, "1.5e300"
		}
	;

	struct CYamlTestSuite_Tests : public NTest::CTest
	{
		void f_DoTests();

	private:
		enum class EStyle
		{
			mc_Any
			, mc_Flow
		};

		template <typename tf_CJson>
		static CStr fsp_Parse(CStr const &_Yaml, EStyle _Style, tf_CJson &o_Value);

		static CStr fsp_ParseError(CStr const &_Yaml);
		static void fsp_ReadWholeFloatsAsIntegers(CJsonSorted &o_Value);

		template <typename tf_CJson>
		static void fsp_ExpectValue(CStr const &_Description, CStr const &_Yaml, EStyle _Style, CJsonSorted const &_Expected, bool _bWholeFloats);

		template <typename tf_CJson>
		static void fsp_TestValue(CStr const &_Description, CStr const &_Yaml, CStr const &_Json, bool _bWholeFloats);

		template <typename tf_CJson>
		static bool fsp_ExpectRoundTrip(CStr const &_Description, CStr const &_Yaml, CJsonSorted const *_pExpected);

		static umint fsp_CountComments(CStr const &_Yaml);
		static CStr fsp_MutateDocument(TCVector<CStr> const &_Documents, CRandomSequence &o_Random);
		void fp_TestMutatedDocuments(TCVector<CStr> const &_Documents);
	};

	// Return an empty string on success or the diagnostic without its source location for parse errors.
	template <typename tf_CJson>
	CStr CYamlTestSuite_Tests::fsp_Parse(CStr const &_Yaml, EStyle _Style, tf_CJson &o_Value)
	{
		try
		{
			o_Value = _Style == EStyle::mc_Flow ? tf_CJson::fs_FromStringYamlFlow(_Yaml) : tf_CJson::fs_FromStringYaml(_Yaml);
		}
		catch (CExceptionParse const &_Exception)
		{
			return _Exception.f_GetSpecific()[0].m_Error;
		}
		catch (NException::CException const &_Exception)
		{
			return _Exception.f_GetErrorStr();
		}

		return {};
	}

	// Recording metadata must leave the diagnostic unchanged.
	CStr CYamlTestSuite_Tests::fsp_ParseError(CStr const &_Yaml)
	{
		CJsonOrdered Value;
		CStr Error = fsp_Parse(_Yaml, EStyle::mc_Any, Value);

		CJsonOrderedYaml MetadataValue;
		DMibExpect(fsp_Parse(_Yaml, EStyle::mc_Any, MetadataValue), ==, Error);

		return Error;
	}

	void CYamlTestSuite_Tests::fsp_ReadWholeFloatsAsIntegers(CJsonSorted &o_Value)
	{
		if (o_Value.f_IsFloat())
		{
			int64 Integer = int64(o_Value.f_Float().f_Get());
			if (fp64(Integer) == o_Value.f_Float())
				o_Value = Integer;
		}
		else if (o_Value.f_IsArray())
		{
			for (auto &Child : o_Value.f_Array())
				fsp_ReadWholeFloatsAsIntegers(Child);
		}
		else if (o_Value.f_IsObject())
		{
			for (auto &Child : o_Value.f_Object())
				fsp_ReadWholeFloatsAsIntegers(Child.f_Value());
		}
	}

	template <typename tf_CJson>
	void CYamlTestSuite_Tests::fsp_ExpectValue(CStr const &_Description, CStr const &_Yaml, EStyle _Style, CJsonSorted const &_Expected, bool _bWholeFloats)
	{
		DMibTestPath(_Description);

		tf_CJson Value;
		CStr Error = fsp_Parse(_Yaml, _Style, Value);
		DMibExpect(Error, ==, "")(_Yaml);

		if (Error.f_IsEmpty())
		{
			auto Comparable = CJsonSorted::fs_FromCompatible(Value);
			if (_bWholeFloats)
				fsp_ReadWholeFloatsAsIntegers(Comparable);

			DMibExpect(Comparable, ==, _Expected)(_Yaml);
		}
	}

	template <typename tf_CJson>
	void CYamlTestSuite_Tests::fsp_TestValue(CStr const &_Description, CStr const &_Yaml, CStr const &_Json, bool _bWholeFloats)
	{
		DMibTestPath(_Description);

		// An empty stream has no JSON reference value. The parser represents it as null.
		auto Expected = _Json.f_Trim().f_IsEmpty() ? CJsonSorted(nullptr) : CJsonSorted::fs_FromString(_Json);

		fsp_ExpectValue<tf_CJson>("Parse", _Yaml, EStyle::mc_Any, Expected, _bWholeFloats);

		tf_CJson Value;
		if (!fsp_Parse(_Yaml, EStyle::mc_Any, Value).f_IsEmpty())
			return;

		fsp_ExpectValue<tf_CJson>("Block", Value.f_ToStringYaml("  ", EJsonDialectFlag_HighPrecisionFloat), EStyle::mc_Any, Expected, _bWholeFloats);
		fsp_ExpectValue<tf_CJson>("Flow", Value.f_ToStringYamlFlow(nullptr, EJsonDialectFlag_HighPrecisionFloat), EStyle::mc_Flow, Expected, _bWholeFloats);
	}

	// With no expected value, rejection is allowed. Accepted inputs must preserve their value in both output styles.
	template <typename tf_CJson>
	bool CYamlTestSuite_Tests::fsp_ExpectRoundTrip(CStr const &_Description, CStr const &_Yaml, CJsonSorted const *_pExpected)
	{
		tf_CJson Value;
		CStr Error = fsp_Parse(_Yaml, EStyle::mc_Any, Value);
		if (_pExpected && (!Error.f_IsEmpty() || CJsonSorted::fs_FromCompatible(Value) != *_pExpected))
		{
			DMibTestPath(_Description);
			DMibExpect(Error, ==, "")(_Yaml);
			DMibExpect(CJsonSorted::fs_FromCompatible(Value), ==, *_pExpected)(_Yaml);

			return false;
		}

		if (!Error.f_IsEmpty())
			return true;

		for (EStyle Style : {EStyle::mc_Any, EStyle::mc_Flow})
		{
			auto fGenerate = [&](tf_CJson const &_Value)
				{
					return Style == EStyle::mc_Flow
						? _Value.f_ToStringYamlFlow(nullptr, EJsonDialectFlag_HighPrecisionFloat)
						: _Value.f_ToStringYaml("  ", EJsonDialectFlag_HighPrecisionFloat)
					;
				}
			;

			CStr Text = fGenerate(Value);

			tf_CJson Reparsed;
			Error = fsp_Parse(Text, Style, Reparsed);
			if (Error.f_IsEmpty() && Reparsed == Value)
			{
				CStr Again = fGenerate(Reparsed);
				if (Again == Text)
					continue;

				// Allow one more pass for comments to move between nodes. The resulting text must then be stable.
				if (fsp_Parse(Again, Style, Reparsed).f_IsEmpty() && Reparsed == Value && fGenerate(Reparsed) == Again)
					continue;
			}

			DMibTestPath("{} {}"_f << _Description << (Style == EStyle::mc_Flow ? "Flow" : "Block"));
			CStr Texts = "Input YAML\n{}\nGenerated YAML\n{}"_f << _Yaml << Text;
			DMibExpect(Error, ==, "")(Texts);
			DMibExpect(Reparsed, ==, Value)(Texts);
			DMibExpect(fGenerate(Reparsed), ==, Text)(_Yaml);

			return false;
		}

		return true;
	}

	umint CYamlTestSuite_Tests::fsp_CountComments(CStr const &_Yaml)
	{
		umint nComments = 0;
		for (auto pYaml = _Yaml.f_GetStr(); *pYaml; ++pYaml)
			nComments += fg_StrStartsWith(pYaml, "#~c-one-two~") != 0;

		return nComments;
	}

	CStr CYamlTestSuite_Tests::fsp_MutateDocument(TCVector<CStr> const &_Documents, CRandomSequence &o_Random)
	{
		CStr Text = _Documents[o_Random.f_Below(_Documents.f_GetLen())];
		for (umint nMutations = 1 + o_Random.f_Below(4); nMutations; --nMutations)
		{
			umint iPosition = o_Random.f_Below(Text.f_GetLen() + 1);
			CStr Before = Text.f_Left(iPosition);
			switch (o_Random.f_Below(4))
			{
			case 0: Text = Before + Text.f_Extract(fg_Min(umint(Text.f_GetLen()), iPosition + 1 + o_Random.f_Below(3))); break;
			case 1:
				{
					CStr const &Other = _Documents[o_Random.f_Below(_Documents.f_GetLen())];
					umint iStart = o_Random.f_Below(Other.f_GetLen() + 1);
					umint nCharacters = 1 + o_Random.f_Below(12);
					Text = Before + Other.f_Extract(iStart, nCharacters) + Text.f_Extract(iPosition);
				}
				break;
			default: Text = Before + gc_Fragments[o_Random.f_Below(sizeof(gc_Fragments) / sizeof(gc_Fragments[0]))] + Text.f_Extract(iPosition); break;
			}
		}

		return Text;
	}

	void CYamlTestSuite_Tests::fp_TestMutatedDocuments(TCVector<CStr> const &_Documents)
	{
		CRandomSequence Random(1);
		umint nFailed = 0;
		umint nAccepted = 0;
		for (umint iDocument = 0; iDocument < 15000 && nFailed < 5; ++iDocument)
		{
			CStr Yaml = fsp_MutateDocument(_Documents, Random);

			CJsonOrdered Value;
			CStr Error = fsp_Parse(Yaml, EStyle::mc_Any, Value);

			CJsonOrderedYaml MetadataValue;
			if (fsp_Parse(Yaml, EStyle::mc_Any, MetadataValue) != Error)
			{
				DMibTestPath("{} Error"_f << iDocument);
				DMibExpect(fsp_Parse(Yaml, EStyle::mc_Any, MetadataValue), ==, Error)(Yaml);
				++nFailed;
			}

			nFailed += !fsp_ExpectRoundTrip<CEJsonSorted>("{} EJson"_f << iDocument, Yaml, nullptr);
			nFailed += !fsp_ExpectRoundTrip<CEJsonOrderedYaml>("{} EJsonMetadata"_f << iDocument, Yaml, nullptr);

			nFailed += !fsp_ExpectRoundTrip<CEJsonSortedYaml>("{} EJsonSortedMetadata"_f << iDocument, Yaml, nullptr);

			if (!Error.f_IsEmpty())
				continue;

			++nAccepted;
			auto Expected = CJsonSorted::fs_FromCompatible(Value);
			nFailed += !fsp_ExpectRoundTrip<CJsonOrdered>("{} Plain"_f << iDocument, Yaml, &Expected);
			nFailed += !fsp_ExpectRoundTrip<CJsonOrderedYaml>("{} Metadata"_f << iDocument, Yaml, &Expected);
			nFailed += !fsp_ExpectRoundTrip<CJsonSortedYaml>("{} SortedMetadata"_f << iDocument, Yaml, &Expected);

			// An ignored directive can consume the inserted marker as ordinary text. Skip marker counts for inputs containing a percent sign.
			if (Yaml.f_FindChar('%') >= 0)
				continue;

			umint nComments = fsp_CountComments(Yaml);
			auto fExpectComments = [&](CStr const &_Description, auto const &_Value)
				{
					umint nBlock = fsp_CountComments(_Value.f_ToStringYaml("  ", EJsonDialectFlag_HighPrecisionFloat));
					umint nFlow = fsp_CountComments(_Value.f_ToStringYamlFlow(nullptr, EJsonDialectFlag_HighPrecisionFloat));
					if (nBlock == nComments && nFlow == nComments)
						return;

					DMibTestPath("{} {}"_f << iDocument << _Description);
					DMibExpect(nBlock, ==, nComments)(Yaml);
					DMibExpect(nFlow, ==, nComments)(Yaml);
					++nFailed;
				}
			;

			fExpectComments("Comments", MetadataValue);
			fExpectComments("SortedComments", CJsonSortedYaml::fs_FromStringYaml(Yaml));
		}

		DMibExpect(nFailed, ==, 0);
		DMibExpect(nAccepted, >, 3000);
	}

	void CYamlTestSuite_Tests::f_DoTests()
	{
		DMibTestSuite("Cases")
		{
			CExeFS ExeFS;
			DMibAssertTrue(fg_OpenExeFS(ExeFS));
			CFileSystemInterface_VirtualFS FileSystem(ExeFS.m_FileSystem);

			auto fRead = [&](CStr const &_Path)
				{
					return CFile::fs_ReadStringFromVector(FileSystem.f_ReadFile(_Path), true);
				}
			;

			umint nCases = 0;
			TCMap<CStr, umint> ListedCases;
			for (auto &YamlPath : FileSystem.f_FindFiles("YamlTestSuite/*", EFileAttrib_File, true))
			{
				if (CFile::fs_GetFile(YamlPath) != "in.yaml")
					continue;

				CStr Directory = CFile::fs_GetPath(YamlPath);
				CStr Case = CFile::fs_MakePathRelative(Directory, CStr("YamlTestSuite"));

				++nCases;

				DMibTestPath("{} {}"_f << Case.f_Replace("/", "-") << fRead(Directory / "===").f_Trim().f_Replace("/", "-"));

				CStr Yaml = fRead(YamlPath);

				CStr Json;
				bool bHasValue = FileSystem.f_FileExists(Directory / "in.json");
				if (bHasValue)
					Json = fRead(Directory / "in.json");

				for (auto &Value : gc_CaseValues)
				{
					if (Case == Value.m_pCase)
					{
						++ListedCases[Case];
						DMibExpectFalse(bHasValue);
						Json = Value.m_pJson;
						bHasValue = true;
					}
				}

				ch8 const *pSkippedError = nullptr;
				for (auto &Skipped : gc_SkippedCases)
				{
					if (Case == Skipped.m_pCase)
					{
						++ListedCases[Case];
						pSkippedError = Skipped.m_pError;
					}
				}

				if (pSkippedError)
					DMibExpect(fsp_ParseError(Yaml), ==, pSkippedError);
				else if (FileSystem.f_FileExists(Directory / "error"))
					DMibExpect(fsp_ParseError(Yaml), !=, "");
				else
				{
					DMibAssertTrue(bHasValue);

					// UGM3 uses JSON integers for the YAML floats 450.00 and 2392.00.
					bool bWholeFloats = Case == "UGM3";
					fsp_TestValue<CJsonOrdered>("Plain", Yaml, Json, bWholeFloats);
					fsp_TestValue<CJsonOrderedYaml>("Metadata", Yaml, Json, bWholeFloats);
				}
			}

			DMibExpect(nCases, ==, 402);

			auto fExpectOneMatch = [&](CStr const &_Case)
				{
					DMibTestPath("Listed {}"_f << _Case.f_Replace("/", "-"));
					DMibExpect(ListedCases[_Case], ==, 1);
				}
			;

			for (auto &Value : gc_CaseValues)
				fExpectOneMatch(Value.m_pCase);

			for (auto &Skipped : gc_SkippedCases)
				fExpectOneMatch(Skipped.m_pCase);
		};

		DMibTestSuite("MutatedDocuments")
		{
			CExeFS ExeFS;
			DMibAssertTrue(fg_OpenExeFS(ExeFS));
			CFileSystemInterface_VirtualFS FileSystem(ExeFS.m_FileSystem);

			TCVector<CStr> Documents;
			auto Paths = FileSystem.f_FindFiles("YamlTestSuite/*", EFileAttrib_File, true);
			Paths.f_Sort();
			for (auto &YamlPath : Paths)
			{
				if (CFile::fs_GetFile(YamlPath) == "in.yaml")
					Documents.f_Insert(CFile::fs_ReadStringFromVector(FileSystem.f_ReadFile(YamlPath), true));
			}

			DMibAssertTrue(!Documents.f_IsEmpty());
			fp_TestMutatedDocuments(Documents);
		};
	}

	DMibTestRegister(CYamlTestSuite_Tests, Malterlib::Encoding);
}
