// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/Yaml>
#include <Mib/CommandLine/AnsiEncodingParse>
#include <Mib/Test/Exception>

namespace
{
	using namespace NMib;
	using namespace NMib::NEncoding;
	using namespace NMib::NStr;

	struct CYamlFlowConvertNullToSpace : public NYaml::CFlowOnlyParseContext
	{
		static constexpr bool mc_bConvertNullToSpace = true;
	};

	struct CYamlUnsignedAsSigned : public NYaml::CParseContext
	{
		static constexpr bool mc_bUnsignedIntegersAsSigned = true;
	};

	struct CYamlOutOfRangeAsFloat : public CYamlUnsignedAsSigned
	{
		static constexpr bool mc_bOutOfRangeIntegersAsFloat = true;
	};

	struct CYamlFewAliasNodes : public NYaml::CParseContext
	{
		static constexpr umint mc_nMaxAliasNodesSmall = 5;
		static constexpr umint mc_nMaxAliasNodesPerByte = 0;
	};

	struct CYamlCustomHooks : public NYaml::CParseContext
	{
		template <typename tf_CParseContext, typename tf_CJson>
		void f_PreParse(tf_CJson &o_Value, uch8 const * &o_pParse);

		template <typename tf_CParseContext, typename tf_CJson>
		void f_ParseAfterValue(tf_CJson &o_Value, uch8 const * &o_pParse);

		template <typename tf_CParseContext, typename tf_CJson>
		void f_PostParse(tf_CJson &o_Value, uch8 const * &o_pParse);

		template <typename tf_CParseContext, typename tf_CStr, typename tf_CJson>
		static bool fs_GenerateValue(tf_CStr &o_String, tf_CJson const &_Value, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags);

		static constexpr bool mc_bCustomParse = true;
		static constexpr bool mc_bCustomGenerate = true;

		static CStr ms_Log;
	};

	CStr CYamlCustomHooks::ms_Log;

	template <typename tf_CParseContext, typename tf_CJson>
	void CYamlCustomHooks::f_PreParse(tf_CJson &o_Value, uch8 const * &o_pParse)
	{
		ms_Log += "<";
	}

	template <typename tf_CParseContext, typename tf_CJson>
	void CYamlCustomHooks::f_ParseAfterValue(tf_CJson &o_Value, uch8 const * &o_pParse)
	{
		if (!o_Value.f_IsInteger())
			return;

		ms_Log += "{}"_f << o_Value.f_Integer();
		++o_Value.f_Integer();
	}

	template <typename tf_CParseContext, typename tf_CJson>
	void CYamlCustomHooks::f_PostParse(tf_CJson &o_Value, uch8 const * &o_pParse)
	{
		ms_Log += ">";
	}

	template <typename tf_CParseContext, typename tf_CStr, typename tf_CJson>
	bool CYamlCustomHooks::fs_GenerateValue(tf_CStr &o_String, tf_CJson const &_Value, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags)
	{
		if (_Value.f_IsArray())
			ms_Log += _pPrettySeparator ? "[block]" : "[flow]";

		if (!_Value.f_IsString() || _Value.f_String() != "custom")
			return false;

		o_String += _pPrettySeparator ? "block" : "flow";

		return true;
	}

	struct CYaml_Tests : public NTest::CTest
	{
		static NStr::CExceptionParse fs_MakeParseException(NStr::CStr const &_Error, uint32 _Line, uint32 _Column, uint32 _Character);

		template <bool tf_bOrdered>
		void f_DoTestsImpl(NStr::CStr const &_Description);
		void f_DoTests();
	};

	NStr::CExceptionParse CYaml_Tests::fs_MakeParseException(NStr::CStr const &_Error, uint32 _Line, uint32 _Column, uint32 _Character)
	{
		NContainer::TCVector<NStr::CParseError> Errors;
		auto &Error = Errors.f_Insert();
		Error.m_Error = _Error;
		Error.m_Location.m_Line = _Line;
		Error.m_Location.m_Column = _Column;
		Error.m_Location.m_Character = _Character;

		return DMibExceptionInstanceParse(NStr::CParseError::fs_ToString(Errors), Errors);
	}

	template <bool tf_bOrdered>
	void CYaml_Tests::f_DoTestsImpl(NStr::CStr const &_Description)
	{
		using CJsonWithMeta = TCConditional<tf_bOrdered, CJsonOrderedYaml, CJsonSortedYaml>;
		using CJsonWithoutMeta = TCConditional<tf_bOrdered, CJsonOrdered, CJsonSorted>;
		using CEJsonWithMeta = TCConditional<tf_bOrdered, CEJsonOrderedYaml, CEJsonSortedYaml>;
		using CEJsonWithoutMeta = TCConditional<tf_bOrdered, CEJsonOrdered, CEJsonSorted>;

		DMibTestSuite(_Description)
		{
			DMibTestCategory("Flow")
			{
				auto Json = CJsonWithoutMeta::fs_FromStringYamlFlow("{a: 1, b: [2, 3], c: true, d: null}");
				DMibExpect(Json.f_IsObject(), ==, true);
				DMibExpect(Json["a"].f_Integer(), ==, 1);
				DMibExpect(Json["b"][0].f_Integer(), ==, 2);
				DMibExpect(Json["b"][1].f_Integer(), ==, 3);
				DMibExpect(Json["c"].f_Boolean(), ==, true);
				DMibExpect(Json["d"].f_IsNull(), ==, true);

				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'it''s'").f_String(), ==, "it's");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"line\\nfeed\"").f_String(), ==, "line\nfeed");
				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow("{a: [1]}").f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Flow);

				auto FlowValueComment = CJsonWithMeta::fs_FromStringYamlFlow
					(
						"{a: 1 # a line\n"
						", b: 2}"
					)
				;
				DMibExpect(FlowValueComment["a"].f_Yaml().f_LineComment(), ==, " # a line");
				DMibExpect(FlowValueComment.f_ToStringYamlFlow(), ==, "{a: 1 # a line\n, b: 2}");

				auto FlowSequenceValueComment = CJsonWithMeta::fs_FromStringYamlFlow
					(
						"[1 # one\n"
						", 2]"
					)
				;
				DMibExpect(FlowSequenceValueComment[0].f_Yaml().f_LineComment(), ==, " # one");
				DMibExpect(FlowSequenceValueComment.f_ToStringYamlFlow(), ==, "[1 # one\n, 2]");
			};

			DMibTestCategory("Anchors")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlFlow("{defaults: &d {x: 1}, service: *d}");
				DMibExpect(Json["defaults"].f_Yaml().f_Anchor(), ==, "d");
				DMibExpect(Json["service"].f_Yaml().f_Alias(), ==, "d");
				DMibExpect(Json["service"]["x"].f_Integer(), ==, 1);
				DMibExpect(Json.f_ToStringYamlFlow(), ==, "{defaults: &d {x: 1}, service: *d}");

				Json["service"]["x"] = 2;
				DMibExpect(Json.f_ToStringYamlFlow(), ==, "{defaults: &d {x: 1}, service: {x: 2}}");

				CJsonWithMeta MissingAnchor(EJsonType_Object);
				MissingAnchor["service"]["x"] = 1;
				MissingAnchor["service"].f_Yaml().f_SetAlias("d");
				DMibExpect(MissingAnchor.f_ToStringYamlFlow(), ==, "{service: {x: 1}}");

				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow("[&d {x: 1}, &d {x: 2}, *d]").f_ToStringYamlFlow(), ==, "[&d {x: 1}, &d {x: 2}, {x: 2}]");
				DMibExpect(CJsonSortedYaml::fs_FromStringYamlFlow("{z: &d {x: 1}, a: *d}").f_ToStringYamlFlow(), ==, "{a: {x: 1}, z: &d {x: 1}}");

				DMibExpectException(CJsonWithMeta::fs_FromStringYamlFlow("{value: &v 123, copy: !!str *v}"), fs_MakeParseException("YAML alias node must not specify properties", 1, 27, 26));
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlFlow("{value: &v \"123\", copy: !!int *v}")
						, fs_MakeParseException("YAML alias node must not specify properties", 1, 31, 30)
					)
				;
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlFlow("{value: &v \"true\", copy: !!bool *v}")
						, fs_MakeParseException("YAML alias node must not specify properties", 1, 33, 32)
					)
				;
				DMibExpectException(CJsonWithMeta::fs_FromStringYamlFlow("{value: &v 123, copy: &a *v}"), fs_MakeParseException("YAML alias node must not specify properties", 1, 27, 26));
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlBlock
						(
							"value: &v 123\n"
							"copy: !!str *v\n"
						)
						, fs_MakeParseException("YAML alias node must not specify properties", 2, 13, 26)
					)
				;
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlBlock
						(
							"value: &v 123\n"
							"copy: &a *v\n"
						)
						, fs_MakeParseException("YAML alias node must not specify properties", 2, 10, 23)
					)
				;

				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {a: &x 1, b: *x}").f_ToStringYamlFlow(), ==, "!Outer {a: &x 1, b: *x}");
				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("!Outer [ &x 1, *x ]").f_ToStringYamlFlow(), ==, "!Outer [&x 1, *x]");
				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {child: !Inner {a: &x 1, b: *x}}").f_ToStringYamlFlow(), ==, "!Outer {child: !Inner {a: &x 1, b: *x}}");

				auto UserTypeBlockAlias = CEJsonWithMeta::fs_FromStringYamlBlock
					(
						"!Outer\n"
						"  a: &x 1\n"
						"  b: *x\n"
					)
				;
				DMibExpect(UserTypeBlockAlias.f_ToStringYaml(), ==, "!Outer\n  a: &x 1\n  b: *x\n");

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("[*foo, &foo 1]"), fs_MakeParseException("Unknown YAML alias", 1, 7, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("{self: &a {self: *a}}"), fs_MakeParseException("cyclic alias not supported", 1, 20, 19));
			};

			DMibTestCategory("PlainSafety")
			{
				CJsonWithMeta Json(EJsonType_Object);
				Json["true"] = "true";
				Json["int"] = "42";
				Json["negative"] = "-1";
				Json["positive"] = "+1";
				Json["leadingDot"] = ".5";
				Json["colon"] = "foo: bar";
				auto Text = Json.f_ToStringYamlFlow();
				DMibExpect(Text.f_Find("\"true\""), >=, 0);
				DMibExpect(Text.f_Find("\"42\""), >=, 0);
				DMibExpect(Text.f_Find("\"-1\""), >=, 0);
				DMibExpect(Text.f_Find("\"+1\""), >=, 0);
				DMibExpect(Text.f_Find("\".5\""), >=, 0);
				DMibExpect(Text.f_Find("\"foo: bar\""), >=, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Text), ==, Json);

				CJsonWithMeta Keys(EJsonType_Object);
				Keys["-1"] = "negative";
				Keys["+1"] = "positive";
				Keys[".5"] = "leadingDot";
				Text = Keys.f_ToStringYamlFlow();
				DMibExpect(Text.f_Find("\"-1\":"), >=, 0);
				DMibExpect(Text.f_Find("\"+1\":"), >=, 0);
				DMibExpect(Text.f_Find("\".5\":"), >=, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Text), ==, Keys);
			};

			DMibTestCategory("DocumentMarkers")
			{
				auto Json = CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n...");
				DMibExpect(Json["a"].f_Integer(), ==, 1);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1} ..."), fs_MakeParseException("Unexpected character after YAML node", 1, 12, 11));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(" ---\n").f_String(), ==, "---");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n--- {b: 2}"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 11));
			};

			DMibTestCategory("DocumentEndMarker")
			{
				DMibTestCategory("EmptyDocument")
				{
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- # settings\n...\n").f_IsNull());

					auto WithComment = CJsonWithMeta::fs_FromStringYaml("--- # settings\n...\n");
					DMibExpectTrue(WithComment.f_IsNull());
					DMibExpect(WithComment.f_Yaml().f_LeadingComment(), ==, " # settings\n");
					DMibExpect(WithComment.f_ToStringYaml().f_Find("# settings"), >=, 0);

					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("---\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("...").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- # c\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- # c\n... # end\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.2\n---\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYamlBlock("---\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYamlFlow("---\n...\n").f_IsNull());
				};

				DMibTestCategory("AfterContent")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1}"));

					auto CommentBeforeEnd = CJsonWithMeta::fs_FromStringYaml("a: 1\n# c\n...\n");
					DMibExpect(CommentBeforeEnd["a"].f_Integer(), ==, 1);
					DMibExpect(CommentBeforeEnd["a"].f_Yaml().f_TrailingComment(), ==, "# c\n");

					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:\n  b: 1\n...\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": {\"b\": 1}}"));

					auto EmptyValue = CJsonWithoutMeta::fs_FromStringYaml("key:\n...\n");
					auto pEmptyValueKey = EmptyValue.f_GetMember("key");
					DMibAssertTrue(pEmptyValueKey != nullptr);
					if (pEmptyValueKey)
						DMibExpectTrue(pEmptyValueKey->f_IsNull());

					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- 1\n...\n"), ==, CJsonWithoutMeta::fs_FromString("[1]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- hello\n...\n").f_String(), ==, "hello");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("---\nhello\n...\n").f_String(), ==, "hello");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n...\n")["a"].f_Integer(), ==, 1);
				};

				DMibTestCategory("CommentBeforeEndOfSequence")
				{
					auto Scalar = CJsonWithMeta::fs_FromStringYaml("- 1\n# c\n...\n");
					DMibExpect(Scalar[0].f_Yaml().f_TrailingComment(), ==, "# c\n");
					DMibExpect(Scalar.f_ToStringYaml(), ==, CJsonWithMeta::fs_FromStringYaml("- 1\n# c\n").f_ToStringYaml());

					auto Mapping = CJsonWithMeta::fs_FromStringYaml("- a: 1\n# c\n...\n");
					DMibExpect(Mapping[0]["a"].f_Integer(), ==, 1);
					DMibExpect(Mapping.f_ToStringYaml().f_Find("# c"), >=, 0);
					DMibExpect(Mapping.f_ToStringYaml(), ==, CJsonWithMeta::fs_FromStringYaml("- a: 1\n# c\n").f_ToStringYaml());
				};

				DMibTestCategory("PropertiesBeforeMarker")
				{
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- &a\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("---\n&a\n...\n").f_IsNull());
					DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- &a\n# c\n\n...\n").f_IsNull());
					DMibExpect(CJsonWithMeta::fs_FromStringYaml("--- &a\n...\n").f_Yaml().f_Anchor(), ==, "a");

					auto Str = CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n...\n");
					DMibAssertTrue(Str.f_IsString());
					DMibExpect(Str.f_String(), ==, "");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("!!str\n...\n"), ==, Str);

					auto fCheckLikeMappingValue = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Value, NStr::CStr const &_Tag)
						{
							DMibTestPath(_Case);
							auto Mapping = tf_CJson::fs_FromStringYaml(NStr::CStr::CFormat("a: {}\n...\n") << _Tag);
							auto pMappingValue = Mapping.f_GetMember("a");
							DMibAssertTrue(pMappingValue != nullptr);
							if (pMappingValue)
								DMibExpect(_Value, ==, *pMappingValue);
						}
					;

					fCheckLikeMappingValue("Str", Str, "!!str");
					fCheckLikeMappingValue("LocalTag", CJsonWithoutMeta::fs_FromStringYaml("--- !local\n...\n"), "!local");
					fCheckLikeMappingValue("LocalTagEJson", CEJsonWithoutMeta::fs_FromStringYaml("--- !local\n...\n"), "!local");

					DMibTestCategory("FlowOnly")
					{
						auto FlowStr = CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n...\n");
						DMibAssertTrue(FlowStr.f_IsString());
						DMibExpect(FlowStr.f_String(), ==, "");
						DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYamlFlow("--- &a\n...\n").f_IsNull());
						DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYamlFlow("--- &a\n").f_IsNull());
						DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!str\n"), ==, FlowStr);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str # c\n"), ==, FlowStr);
						DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\nb: 1\n"), fs_MakeParseException("Block-style YAML is not allowed in this context", 1, 10, 9));
					};

					DMibTestCategory("LineComment")
					{
						auto fCheckLineComment = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
							{
								DMibTestPath(_Case);
								auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
								DMibExpect(Value.f_Yaml().f_Anchor(), ==, "a");
								DMibExpect(Value.f_Yaml().f_LineComment(), ==, " # c");

								auto Generated = Value.f_ToStringYaml();
								DMibExpect(Generated.f_Find("# c"), >=, 0);
								DMibExpect(Generated.f_Find(" \n"), <, 0);

								auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
								DMibExpect(Reparsed, ==, Value);
								DMibExpect(Reparsed.f_Yaml().f_LineComment(), ==, " # c");
								DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
							}
						;

						fCheckLineComment("Empty", "--- &a # c\n...\n");
						fCheckLineComment("Mapping", "--- &a # c\nb: 1\n");
					};
				};

				DMibTestCategory("StartMarkerBeforeContent")
				{
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n--- b\n"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 4));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- &a\n--- b\n"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 7));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n---\nb\n"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 4));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- # c\n---\nkey: v\n"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 8));
				};

				DMibTestCategory("HashAfterDotsIsContent")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("...#x\n").f_String(), ==, "...#x");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("---#x\n").f_String(), ==, "---#x");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...#k: 2\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1, \"...#k\": 2}"));
				};

				DMibTestCategory("IndentedIsContent")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("---\n  ...\n").f_String(), ==, "...");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:\n  ...\n")["a"].f_String(), ==, "...");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: ...\n")["a"].f_String(), ==, "...");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- ...\n")[0].f_String(), ==, "...");
				};

				DMibTestCategory("SecondDocument")
				{
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n...\n--- 1\n"), fs_MakeParseException("Expected end of input after one YAML document", 3, 1, 8));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...\n---\nb: 2\n"), fs_MakeParseException("Expected end of input after one YAML document", 3, 1, 9));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...\nb: 2\n"), fs_MakeParseException("Unexpected character after YAML document", 3, 1, 9));
				};
			};

			DMibTestCategory("PropertiesOnOwnLine")
			{
				DMibTestCategory("TagAppliesToScalarText")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\nfoo\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n42\n").f_String(), ==, "42");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!int\n42\n").f_Integer(), ==, 42);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("!!str\n'q'\n").f_String(), ==, "q");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\nfoo\nbar\n").f_String(), ==, "foo bar");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n|\n  t\n").f_String(), ==, "t\n");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  foo\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  42\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"42\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  foo\n  bar\nb: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo bar\", \"b\": 1}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  |\n    t\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"t\\n\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- !!int\n  7\n"), ==, CJsonWithoutMeta::fs_FromString("[7]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n- a\n"), DMibErrorInstance("YAML scalar tag requires a scalar value"));
				};

				DMibTestCategory("PropertyAndContentLineComments")
				{
					auto fCheckRoundTrip = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
						{
							DMibTestPath(_Case);
							auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);

							auto Generated = Value.f_ToStringYaml();
							DMibExpect(Generated.f_Find("# c"), >=, 0);
							DMibExpect(Generated.f_Find("# d"), >=, 0);

							auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
							DMibExpect(Reparsed, ==, Value);
							DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
						}
					;

					fCheckRoundTrip("AnchorPlain", "--- &a # c\nfoo # d\n");
					fCheckRoundTrip("TagPlain", "--- !!str # c\nfoo # d\n");
					fCheckRoundTrip("AnchorFlow", "--- &a # c\n{b: 1} # d\n");
					fCheckRoundTrip("TagLiteral", "--- !!str # c\n| # d\n  t\n");
					fCheckRoundTrip("MappingValueAnchor", "a: &x # c\n  foo # d\n");
					fCheckRoundTrip("MappingValueTag", "a: !!str # c\n  foo # d\n");

					auto Plain = CJsonWithMeta::fs_FromStringYaml("--- &a # c\nfoo # d\n");
					DMibExpect(Plain.f_String(), ==, "foo");
					DMibExpect(Plain.f_Yaml().f_LineComment(), ==, " # c # d");

					auto MappingValue = CJsonWithMeta::fs_FromStringYaml("a: !!str # c\n  foo # d\n");
					DMibExpect(MappingValue["a"].f_String(), ==, "foo");
					DMibExpect(MappingValue["a"].f_Yaml().f_LineComment(), ==, " # c # d");
				};

				DMibTestCategory("RootUserTypeLineComment")
				{
					auto Value = CEJsonWithMeta::fs_FromStringYaml("--- !local # c\nb: 1\n");
					DMibExpect(Value.f_Yaml().f_LineComment(), ==, " # c");

					auto Generated = Value.f_ToStringYaml();
					DMibExpect(Generated.f_Find("# c"), >=, 0);

					auto Reparsed = CEJsonWithMeta::fs_FromStringYaml(Generated);
					DMibExpect(Reparsed, ==, Value);
					DMibExpect(Reparsed.f_Yaml().f_LineComment(), ==, " # c");
					DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
				};

				DMibTestCategory("LeadingCommentBeforeScalar")
				{
					auto fCheckRoundTrip = [&](NStr::CStr const &_Case, CJsonWithMeta const &_Value)
						{
							DMibTestPath(_Case);
							auto Generated = _Value.f_ToStringYaml();
							DMibExpect(Generated.f_Find("# lead"), >=, 0);

							auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
							DMibExpect(Reparsed, ==, _Value);
							DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
						}
					;

					auto Root = CJsonWithMeta::fs_FromStringYaml("--- !!str\n# lead\nfoo\n");
					DMibExpect(Root.f_String(), ==, "foo");
					DMibExpect(Root.f_Yaml().f_LeadingComment(), ==, "# lead\n");
					fCheckRoundTrip("Root", Root);

					auto Mapping = CJsonWithMeta::fs_FromStringYaml("a: !!str\n  # lead\n  foo\n");
					auto AnchorOnly = CJsonWithMeta::fs_FromStringYaml("a: &x\n  # lead\n  foo\n");
					DMibExpect(Mapping["a"].f_String(), ==, "foo");
					DMibExpect(Mapping["a"].f_Yaml().f_LeadingComment(), ==, AnchorOnly["a"].f_Yaml().f_LeadingComment());
					DMibExpect(Mapping["a"].f_Yaml().f_LeadingComment().f_Find("# lead"), >=, 0);
					fCheckRoundTrip("MappingValue", Mapping);
				};

				DMibTestCategory("FlowOnlyContentAfterLineBreak")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\nfoo\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n\"foo\"\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!map\n{a: 1}\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("[!!str\n foo]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[!!str\n foo]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- &a\nfoo\n").f_String(), ==, "foo");
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n- a\n"), fs_MakeParseException("Block-style YAML is not allowed in this context", 1, 10, 9));
				};

				DMibTestCategory("AliasAfterProperties")
				{
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: &x foo\nb: !!str\n  *x\n"), fs_MakeParseException("YAML alias node must not specify properties", 3, 3, 21));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: &x foo\nb: !!int\n  *x\n"), fs_MakeParseException("YAML alias node must not specify properties", 3, 3, 21));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: &x foo\nb: &y\n  *x\n"), fs_MakeParseException("YAML alias node must not specify properties", 3, 3, 18));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n*x\n"), fs_MakeParseException("YAML alias node must not specify properties", 2, 1, 10));

					auto Untagged = CJsonWithoutMeta::fs_FromStringYaml("a: &x foo\nb:\n  *x\n");
					DMibExpect(Untagged, ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\", \"b\": \"foo\"}"));
				};

				DMibTestCategory("AliasKeyAfterProperties")
				{
					auto Expected = CJsonWithoutMeta::fs_FromString("{\"a\": \"key\", \"b\": {\"key\": 1}}");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: &k key\nb: &m\n  *k : 1\n"), ==, Expected);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: &k key\nb: !!map\n  *k : 1\n"), ==, Expected);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml("a: &k key\nb: &m\n  *k : 1\n")["b"].f_Yaml().f_Anchor(), ==, "m");
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[&k key, {&m\n *k : 1}]"), fs_MakeParseException("YAML alias node must not specify properties", 1, 11, 10));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !t\n*y : v\n"), fs_MakeParseException("Unknown YAML alias", 2, 3, 9));
				};

				DMibTestCategory("LeadingCommentsJoined")
				{
					auto Root = CJsonWithMeta::fs_FromStringYaml("# settings\n--- !!str\n# lead\nfoo\n");
					DMibExpect(Root.f_String(), ==, "foo");
					DMibExpect(Root.f_Yaml().f_LeadingComment(), ==, "# settings\n# lead\n");

					auto InFlow = CJsonWithMeta::fs_FromStringYaml("[!!str # c\n # lead\n foo]");
					DMibAssertTrue(InFlow.f_IsArray());
					if (InFlow.f_IsArray())
					{
						DMibExpect(InFlow[0].f_String(), ==, "foo");
						DMibExpect(InFlow[0].f_Yaml().f_LeadingComment().f_Find("# lead"), >=, 0);
					}
				};

				DMibTestCategory("CollectionAtPropertiesIndent")
				{
					auto Mapping = CJsonWithoutMeta::fs_FromString("{\"x\": {\"b\": 1}}");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  &a\n  b: 1\n"), ==, Mapping);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  !!map\n  b: 1\n"), ==, Mapping);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml("x:\n  &a\n  b: 1\n")["x"].f_Yaml().f_Anchor(), ==, "a");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("-\n  &a\n  b: 1\n"), ==, CJsonWithoutMeta::fs_FromString("[{\"b\": 1}]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  &a\n  - 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": [1]}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  !!str\n  foo\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  &a\ny: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": null, \"y\": 1}"));
				};

				DMibTestCategory("FlowKeyAfterPropertiesLine")
				{
					auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, uint32 _Line, uint32 _Column, uint32 _Character)
						{
							DMibTestPath(_Case);
							DMibExpectException
								(
									CJsonWithoutMeta::fs_FromStringYaml(_Yaml)
									, fs_MakeParseException("This looks like a flow collection used as a key. Only string keys are supported", _Line, _Column, _Character)
								)
							;
						}
					;

					fCheck("Tags", "--- !!map\n!t [x]: v\n", 2, 4, 13);
					fCheck("Quotes", "--- !!map\n!t [\"]\\\"\", it's]: v\n", 2, 4, 13);
					fCheck("Nested", "a: !!map\n  !t {x: [y]}: v\n", 2, 6, 14);
					fCheck("DoubledQuote", "--- &m\n&k ['a''b]c', '''', '']: v\n", 2, 4, 10);
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!seq\n!!seq [x]\n"), fs_MakeParseException("A YAML node can have only one tag", 2, 1, 10));
				};

				DMibTestCategory("CommentsBetweenSplitProperties")
				{
					auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty, NStr::CStr const &_Yaml, NStr::CStr const &_Expected)
						{
							DMibTestPath(_Case);
							DMibExpect(tf_CJson::fs_FromStringYaml(_Yaml).f_ToStringYaml(), ==, _Expected);
						}
					;

					fCheck("Mapping", CEJsonWithMeta(), "a: !t\n  # one\n  &x\n  # two\n  b: 1\n", "  # one\na: !t &x\n  # two\n  b: 1\n");
					fCheck("Sequence", CEJsonWithMeta(), "a: !t\n  # one\n  &x\n  # two\n  - 1\n", "  # one\na: !t &x\n  # two\n  - 1\n");
					fCheck("BlockScalar", CJsonWithMeta(), "a: !!str\n  # one\n  &x\n  # two\n  |\n  text\n", "  # one\n  # two\na: !!str &x |\n  text\n");
					fCheck("RootMapping", CJsonWithMeta(), "--- !!map\n# one\n&x\n# two\nb: 1\n", "# one\n!!map &x\n  # two\n  b: 1\n");
					fCheck("RootBlockScalar", CJsonWithMeta(), "--- !!str\n# one\n&x\n# two\n|\n text\n", "# one\n# two\n!!str &x |\n  text\n");

					auto CoreMapping = CJsonWithMeta::fs_FromStringYaml("a: !!map\n  # one\n  &x\n  # two\n  b: 1\n");
					DMibExpect(CoreMapping["a"].f_Object().f_OrderedIterator()->f_KeyYaml().f_LeadingComment(), ==, "  # one\n  # two\n");
				};

				DMibTestCategory("SequenceEntryProperties")
				{
					auto fCheckRoundTrip = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
						{
							DMibTestPath(_Case);
							auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
							auto Generated = Value.f_ToStringYaml();
							DMibExpect(Generated, ==, _Yaml);
							DMibExpect(CJsonWithMeta::fs_FromStringYaml(Generated).f_ToStringYaml(), ==, Generated);
						}
					;

					fCheckRoundTrip("Anchor", "- &a\n  b: 1\n");
					fCheckRoundTrip("AnchorComment", "- &a # c\n  b: 1\n");
				};

				DMibTestCategory("PropertiesSplitAcrossLines")
				{
					auto Str = CJsonWithMeta::fs_FromStringYaml("a: !!str\n  &b 42\n");
					DMibExpect(Str, ==, CJsonWithMeta::fs_FromString("{\"a\": \"42\"}"));
					DMibExpect(Str["a"].f_Yaml().f_Anchor(), ==, "b");
					DMibExpect(Str["a"].f_Yaml().f_TagResolved(), ==, "tag:yaml.org,2002:str");

					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!int\n&b 42\n").f_Integer(), ==, 42);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml("--- !!int\n&b 42\n").f_Yaml().f_Anchor(), ==, "b");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!int\n  &b 42\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 42}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  &b\n  42\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"42\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  &b 42\nc: *b\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"42\", \"c\": \"42\"}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!map\n  &b c: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": {\"c\": 1}}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[!!str\n &b 42]"), ==, CJsonWithoutMeta::fs_FromString("[\"42\"]"));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  !!int 42\n"), fs_MakeParseException("A YAML node can have only one tag", 2, 3, 11));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n!!int 42\n"), fs_MakeParseException("A YAML node can have only one tag", 2, 1, 10));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: &x\n  &y 1\n"), fs_MakeParseException("A YAML node can have only one anchor", 2, 3, 8));
				};
			};

			DMibTestCategory("FlowIndicatorsOutsideFlowCollections")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\nfoo, bar\n").f_String(), ==, "foo, bar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\na [b]\n").f_String(), ==, "a [b]");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("foo, bar\n").f_String(), ==, "foo, bar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- foo, bar\n").f_String(), ==, "foo, bar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- a {b}\nc]\n").f_String(), ==, "a {b} c]");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[a, b]\n"), ==, CJsonWithoutMeta::fs_FromString("[\"a\", \"b\"]"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[a [b]]\n"), fs_MakeParseException("YAML flow plain scalar cannot contain a flow indicator", 1, 4, 3));
			};

			DMibTestCategory("CommentInScalarLine")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\nfoo # note: x\n").f_String(), ==, "foo");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: !!str\n  foo # note: x\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:\n  foo # note: x\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("it's: x\n"), ==, CJsonWithoutMeta::fs_FromString("{\"it's\": \"x\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:\n  it's: x\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": {\"it's\": \"x\"}}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("'it''s: x': y\n"), ==, CJsonWithoutMeta::fs_FromString("{\"it's: x\": \"y\"}"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\nfoo # note: x\n"), fs_MakeParseException("Unexpected character after YAML document", 2, 1, 5));
			};

			DMibTestCategory("PlainScalarFirstCharacter")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(",x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("]\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("}x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- , a\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 5, 4));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[&a\n - x]"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 2, 2, 5));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- -x\n").f_String(), ==, "-x");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- :x\n").f_String(), ==, ":x");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[a, , b]"), fs_MakeParseException("Empty entry in YAML flow sequence", 1, 5, 4));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[,x]"), fs_MakeParseException("Empty entry in YAML flow sequence", 1, 2, 1));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[a, b,]"), ==, CJsonWithoutMeta::fs_FromString("[\"a\", \"b\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |\n  x\n").f_String(), ==, "x\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- >\n  a\n  b\n").f_String(), ==, "a b\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str |\n  42\n").f_String(), ==, "42\n");

				auto Literal = CJsonWithMeta::fs_FromStringYaml("--- | # c\n  x\n");
				DMibExpect(Literal.f_String(), ==, "x\n");
				DMibExpect(Literal.f_Yaml().f_LineComment(), ==, " # c");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Literal.f_ToStringYaml()), ==, Literal);
			};

			DMibTestCategory("ExplicitKeyLineComment")
			{
				auto Expected = CJsonWithoutMeta::fs_FromString("{\"a\": 1, \"foo\": \"v\"}");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n? foo # c\n: v\n"), ==, Expected);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n? \"foo\" # c\n: v\n"), ==, Expected);

				auto WithMeta = CJsonWithMeta::fs_FromStringYaml("? a # c\n: v\nb: 1\n");
				auto iEntry = WithMeta.f_Object().f_OrderedIterator();
				DMibAssertTrue(iEntry);
				if (iEntry)
					DMibExpect(iEntry->f_KeyYaml().f_LineComment(), ==, " # c");

				auto Generated = WithMeta.f_ToStringYaml();
				DMibExpect(Generated.f_Find("# c"), >=, 0);

				auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
				DMibExpect(Reparsed, ==, WithMeta);
				DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);

				auto KeyComment = CJsonWithMeta::fs_FromStringYaml("a: # c\n  42\n");
				auto KeyCommentGenerated = KeyComment.f_ToStringYaml();
				DMibExpect(KeyCommentGenerated.f_Find("# c"), >=, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(KeyCommentGenerated), ==, KeyComment);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(KeyCommentGenerated).f_ToStringYaml(), ==, KeyCommentGenerated);
			};

			DMibTestCategory("CompactMappingEntryKeys")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- it's: x\n"), ==, CJsonWithoutMeta::fs_FromString("[{\"it's\": \"x\"}]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- a#b: 1\n"), ==, CJsonWithoutMeta::fs_FromString("[{\"a#b\": 1}]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- a:b: 1\n"), ==, CJsonWithoutMeta::fs_FromString("[{\"a:b\": 1}]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- foo # note: x\n"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- 'it''s: x': y\n"), ==, CJsonWithoutMeta::fs_FromString("[{\"it's: x\": \"y\"}]"));
			};

			DMibTestCategory("RootBlockScalarColumnZero")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |\nfoo\n").f_String(), ==, "foo\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- >\nline1\nline2\n").f_String(), ==, "line1 line2\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str |\n42\n").f_String(), ==, "42\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.2\n--- |\n%!PS-Adobe-2.0\n...\n").f_String(), ==, "%!PS-Adobe-2.0\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("---\n|\nfoo\n").f_String(), ==, "foo\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |1\n x\n").f_String(), ==, " x\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |\nfoo\n...\n").f_String(), ==, "foo\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  |\n  text\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"text\\n\"}"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- |\nfoo\n---\nbar\n"), fs_MakeParseException("Expected end of input after one YAML document", 3, 1, 10));
			};

			DMibTestCategory("EmptyBlockScalar")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |\n...\n").f_String(), ==, "");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- |\n").f_String(), ==, "");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |\n\n\nb: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\", \"b\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |-\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >+\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |\n  x\n\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"x\\n\"}"));
			};

			DMibTestCategory("IndicatorBeforeHash")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("?#x\n").f_String(), ==, "?#x");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("?#x: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"?#x\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("-#x\n").f_String(), ==, "-#x");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("-#x: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"-#x\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:#b\n").f_String(), ==, "a:#b");
			};

			DMibTestCategory("BlockPlainScalarFirstCharacter")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: ]x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: ,x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("- %x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: @x\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 4, 3));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: -x\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"-x\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: x]\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"x]\"}"));
			};

			DMibTestCategory("FlowKeyPropertyComments")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Comment)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value, ==, CJsonWithMeta::fs_FromString("{\"k\": \"v\"}"));

						auto iEntry = Value.f_Object().f_OrderedIterator();
						DMibAssertTrue(iEntry);
						if (iEntry)
						{
							DMibExpect(iEntry->f_KeyYaml().f_Anchor(), ==, "a");
							DMibExpect(iEntry->f_KeyYaml().f_LeadingComment().f_Find(_Comment), >=, 0);
						}

						auto Generated = Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find(_Comment), >=, 0);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(Generated).f_ToStringYaml(), ==, Generated);
					}
				;

				fCheck("SameLine", "{&a # c\n k: v}", "# c");
				fCheck("OwnLine", "{&a\n # note\n k: v}", "# note");
			};

			DMibTestCategory("ExplicitKeyAndColonComments")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("? a # c\n: # d\n  v\n");
				DMibExpect(Value, ==, CJsonWithMeta::fs_FromString("{\"a\": \"v\"}"));

				auto iEntry = Value.f_Object().f_OrderedIterator();
				DMibAssertTrue(iEntry);
				if (iEntry)
					DMibExpect(iEntry->f_KeyYaml().f_LineComment(), ==, " # c # d");

				auto Generated = Value.f_ToStringYaml();
				DMibExpect(Generated.f_Find("# c # d"), >=, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Generated).f_ToStringYaml(), ==, Generated);
			};

			DMibTestCategory("MultiLinePlainAtNodeIndent")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  !!str\n  foo\n  bar\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo bar\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n  bar\ny: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo bar\", \"y\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("-\n  foo\n  bar\n"), ==, CJsonWithoutMeta::fs_FromString("[\"foo bar\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- &a\nfoo\nbar\n").f_String(), ==, "foo bar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- &a\nfoo\n...\n").f_String(), ==, "foo");
			};

			DMibTestCategory("KeyCommentBeforeEmptyValue")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("a: # c\nb: 1\n");
				DMibExpect(Value.f_ToStringYaml(), ==, "a: # c\nb: 1\n");

				auto WithAlias = CJsonWithMeta::fs_FromStringYaml("a: # c\nb: &x 1\nc: *x\n");
				auto Generated = WithAlias.f_ToStringYaml();
				DMibExpect(Generated.f_Find("*x"), >=, 0);

				auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
				DMibExpect(Reparsed, ==, WithAlias);
				DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
			};

			DMibTestCategory("PlainContinuationStops")
			{
				auto CommentLine = CJsonWithMeta::fs_FromStringYaml("x:\n  foo\n  # c\ny: 1\n");
				DMibExpect(CommentLine, ==, CJsonWithMeta::fs_FromString("{\"x\": \"foo\", \"y\": 1}"));
				DMibExpect(CommentLine["x"].f_Yaml().f_LineComment(), ==, "");
				DMibExpect(CommentLine.f_ToStringYaml().f_Find("foo  # c"), <, 0);
				DMibExpect(CommentLine.f_ToStringYaml().f_Find("# c"), >=, 0);

				auto Deeper = CJsonWithMeta::fs_FromStringYaml("x: foo\n  # c\ny: 1\n");
				DMibExpect(Deeper, ==, CJsonWithMeta::fs_FromString("{\"x\": \"foo\", \"y\": 1}"));
				DMibExpect(Deeper["x"].f_Yaml().f_LineComment(), ==, "");

				auto Root = CJsonWithMeta::fs_FromStringYaml("--- &a\nfoo\n# c\n");
				DMibExpect(Root.f_String(), ==, "foo");
				DMibExpect(Root.f_Yaml().f_LineComment(), ==, "");
				DMibExpect(Root.f_Yaml().f_TrailingComment().f_Find("# c"), >=, 0);

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n  bar # c\ny: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo bar\", \"y\": 1}"));

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n  bar: 1\n"), fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 3, 6, 14));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- &a\nfoo\nb: 1\n"), fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 3, 2, 12));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: foo\n  b: 1\n"), fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 2, 4, 10));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: foo\n  b:c\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo b:c\"}"));
			};

			DMibTestCategory("PlainScalarEmptyLines")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("foo\n\nbar\n").f_String(), ==, "foo\nbar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("foo\n\n\nbar\n").f_String(), ==, "foo\n\nbar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- foo\n\nbar\n").f_String(), ==, "foo\nbar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- &a\nfoo\n\nbar\n").f_String(), ==, "foo\nbar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n\n  bar\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo\\nbar\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: foo\n\n  bar\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\\nbar\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: foo\n  \n  bar\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\\nbar\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[foo\n\n bar]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\\nbar\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("foo   \nbar\n").f_String(), ==, "foo bar");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: foo\n\nb: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"foo\", \"b\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("foo\n\n").f_String(), ==, "foo");
			};

			DMibTestCategory("RootPlainScalarCommentLine")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value.f_String(), ==, "foo");
						DMibExpect(Value.f_Yaml().f_LineComment(), ==, "");

						auto Generated = Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find("# c"), >=, 0);
						DMibExpect(Generated.f_Find("foo  # c"), <, 0);
					}
				;

				fCheck("Plain", "foo\n  # c\n");
				fCheck("AfterMarker", "--- foo\n  # c\n");
				fCheck("ColumnZero", "foo\n# c\n");
			};

			DMibTestCategory("FlowCollectionLines")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[\n\"-c\", \"core.editor: vim\"\n]"), ==, CJsonWithoutMeta::fs_FromString("[\"-c\", \"core.editor: vim\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("{\"args\": [\n\"a\", \"b: c\"\n]}"), ==, CJsonWithoutMeta::fs_FromString("{\"args\": [\"a\", \"b: c\"]}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("[\n\"a\", \"b: c\"\n]"), ==, CJsonWithoutMeta::fs_FromString("[\"a\", \"b: c\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[\n? a\n]"), ==, CJsonWithoutMeta::fs_FromString("[{\"a\": null}]"));
			};

			DMibTestCategory("BlockScalarIndentationIndicator")
			{
				auto fCheckRoundTrip = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, CJsonWithMeta const &_Expected)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value, ==, _Expected);

						auto Generated = Value.f_ToStringYaml();
						auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
						DMibExpect(Reparsed, ==, _Expected);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
					}
				;

				fCheckRoundTrip("Root", "--- |1\n x\n", CJsonWithMeta::fs_FromString("\" x\\n\""));
				fCheckRoundTrip("SequenceEntry", "- |1\n  x\n", CJsonWithMeta::fs_FromString("[\" x\\n\"]"));
				fCheckRoundTrip("SequenceEntryOwnLine", "-\n  |1\n   x\n", CJsonWithMeta::fs_FromString("[\"  x\\n\"]"));
				fCheckRoundTrip("MappingValue", "a: |2\n    x\n", CJsonWithMeta::fs_FromString("{\"a\": \"  x\\n\"}"));
				fCheckRoundTrip("MappingValueOwnLine", "a:\n  |2\n    x\n", CJsonWithMeta::fs_FromString("{\"a\": \"  x\\n\"}"));
				fCheckRoundTrip("AfterKeyComment", "a: # c\n  |2\n     x\n", CJsonWithMeta::fs_FromString("{\"a\": \"   x\\n\"}"));
				fCheckRoundTrip("OwnLineLessIndentedContent", "a:\n    |\n  text\n", CJsonWithMeta::fs_FromString("{\"a\": \"text\\n\"}"));
			};

			DMibTestCategory("FoldedKeepEmptyLines")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >+\n\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\\n\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >+\n\nb: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\\n\", \"b\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >+"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: >\n\n  foo\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": \"\\nfoo\\n\"}"));
			};

			DMibTestCategory("SameLineMappingValueText")
			{
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYaml("message: Can't connect: timeout\n")
						, fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 1, 23, 22)
					)
				;
				DMibExpect
					(
						CJsonWithoutMeta::fs_FromStringYaml("- message: \"Can't connect: timeout\"\n")
						, ==
						, CJsonWithoutMeta::fs_FromString("[{\"message\": \"Can't connect: timeout\"}]")
					)
				;
			};

			DMibTestCategory("CommentIndentedLessThanCollection")
			{
				auto Sequence = CJsonWithMeta::fs_FromStringYaml("items:\n  - a\n# c\n  - b\nx: 1\n");
				DMibExpect(Sequence, ==, CJsonWithMeta::fs_FromString("{\"items\": [\"a\", \"b\"], \"x\": 1}"));
				DMibExpect(Sequence["items"][1].f_Yaml().f_LeadingComment(), ==, "# c\n");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Sequence.f_ToStringYaml()), ==, Sequence);

				auto Mapping = CJsonWithMeta::fs_FromStringYaml("m:\n# first\n  a: 1\n # c\n  b: 2\n# after\nx: 1\n");
				DMibExpect(Mapping, ==, CJsonWithMeta::fs_FromString("{\"m\": {\"a\": 1, \"b\": 2}, \"x\": 1}"));
				DMibExpect(Mapping["x"].f_Yaml().f_LeadingComment(), ==, "# after\n");

				auto Explicit = CJsonWithoutMeta::fs_FromString("{\"m\": {\"a\": \"b\"}}");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("m:\n  ? a\n# c\n  : b\n"), ==, Explicit);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("m:\n  ? a\n\t# c\n  : b\n"), ==, Explicit);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("m:\n  ? a\n# c\n  : b\n").f_ToStringYaml().f_Find("# c"), >=, 0);

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: # c\n# d\n  1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1}"));
			};

			DMibTestCategory("TwoPropertiesOnOneLine")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: !!str !!int 1\n"), fs_MakeParseException("A YAML node can have only one tag", 1, 10, 9));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[&a &b 1]"), fs_MakeParseException("A YAML node can have only one anchor", 1, 5, 4));
			};

			DMibTestCategory("FlowKeyAfterOtherEntries")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n[b, c]: 2\n"), fs_MakeParseException("complex YAML keys not supported", 2, 1, 5));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[? a : b : c]"), fs_MakeParseException("Missing closing ] for YAML sequence", 1, 10, 9));
			};

			DMibTestCategory("FlowCollectionIndentation")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: [\n  1\n]\nb: 2\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": [1], \"b\": 2}"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: [\"x\n]y\"]"), fs_MakeParseException("Insufficient indentation on YAML continuation line", 2, 1, 7));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: [\n1\n]\n"), fs_MakeParseException("Insufficient indentation on YAML continuation line", 2, 1, 5));

				auto fCheckAfterProperties = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Error, uint32 _Line, uint32 _Column, uint32 _Character)
					{
						DMibTestPath(_Case);
						DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(_Yaml), fs_MakeParseException(_Error, _Line, _Column, _Character));
						DMibExpectException(CJsonWithMeta::fs_FromStringYaml(_Yaml), fs_MakeParseException(_Error, _Line, _Column, _Character));
					}
				;

				NStr::CStr IndentError = "Insufficient indentation on YAML continuation line";
				NStr::CStr MarkerError = "YAML document marker inside a flow collection or a quoted scalar";
				fCheckAfterProperties("Tag", "a: [!!str\nfoo]", IndentError, 2, 1, 10);
				fCheckAfterProperties("TabAfterAnchor", "a: [&x\n\tfoo]", IndentError, 2, 2, 8);
				fCheckAfterProperties("MarkerAfterAnchor", "[&x\n--- y]", MarkerError, 2, 1, 4);
				fCheckAfterProperties("TagWithComment", "a: [!!str # c\nfoo]", IndentError, 2, 1, 14);
				fCheckAfterProperties("CommentLine", "a: [!!str # c\n# d\nfoo]", IndentError, 3, 1, 18);
				fCheckAfterProperties("MoreProperties", "a: [!!str\n&x foo]", IndentError, 2, 1, 10);
				fCheckAfterProperties("MappingValue", "a: {b: !!str\nfoo}", IndentError, 2, 1, 13);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: [!!str # c\n # d\n foo, !!str\n]\nb: 2\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": [\"foo\", \"\"], \"b\": 2}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[!!str\nfoo]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
			};

			DMibTestCategory("TabsBeforeCommentsAndValues")
			{
				auto Mapping = CJsonWithoutMeta::fs_FromString("{\"a\": {\"b\": 1}, \"d\": 2}");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a:\n  b: 1\n\t# c\nd: 2\n"), ==, Mapping);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("a:\n  b: 1\n\t# c\nd: 2\n"), ==, CJsonWithMeta::fs_FromCompatible(Mapping));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("items:\n  - a\n \t# note\n  - b\n"), ==, CJsonWithoutMeta::fs_FromString("{\"items\": [\"a\", \"b\"]}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!map\n\t# note\na: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("&a\n  \t\n- x\n"), ==, CJsonWithoutMeta::fs_FromString("[\"x\"]"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("key: # c\n  \tvalue\n"), ==, CJsonWithoutMeta::fs_FromString("{\"key\": \"value\"}"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("key: # c\n  \ta: 1\n"), fs_MakeParseException("Tabs are not allowed in YAML block indentation", 2, 3, 11));
			};

			DMibTestCategory("IndentedMarkerAfterRoot")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml(_Yaml), NStr::CExceptionParse);
					}
				;

				fCheck("Flow", "[a]\n  ...\n");
				fCheck("Quoted", "\"x\"\n  ...\n");
				fCheck("Literal", "--- |\n  foo\n ...\n");
				fCheck("Start", "[a]\n ---\n");
			};

			DMibTestCategory("LoneCarriageReturns")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\r# c\rb: 2\r"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1, \"b\": 2}"));
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("a: 1\r\n# c\r\nb: 2\r\n")["b"].f_Yaml().f_LeadingComment(), ==, "# c\n");
			};

			DMibTestCategory("IntegersWithPrefix")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[0x1F, 0o17, 0x, 0xG]"), ==, CJsonWithoutMeta::fs_FromString("[31, 15, \"0x\", \"0xG\"]"));

				auto Keys = CJsonWithoutMeta::fs_FromString("{\"0x1F\": \"red\", \"0o17\": \"x\", \"0xFFFFFFFFFFFFFFFFFF\": 1}");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("0x1F: red\n0o17: x\n0xFFFFFFFFFFFFFFFFFF: 1\n"), ==, Keys);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("{0x1F: red, 0o17: x, 0xFFFFFFFFFFFFFFFFFF: 1}"), ==, Keys);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[0x1F: red]"), ==, CJsonWithoutMeta::fs_FromString("[{\"0x1F\": \"red\"}]"));

				auto fCheckKey = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Json)
					{
						DMibTestPath(_Case);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(_Yaml), ==, CJsonWithoutMeta::fs_FromString(_Json));
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(_Yaml), ==, CJsonWithMeta::fs_FromString(_Json));
					}
				;

				fCheckKey("Explicit", "? 0x1F\n: 0x1F\n", "{\"0x1F\": 31}");
				fCheckKey("ExplicitAnchor", "? &a 0x1F\n: v\n", "{\"0x1F\": \"v\"}");
				fCheckKey("ExplicitTag", "%TAG !e! tag:example.com,2000:\n---\n? !e!t 0x10\n: v\n", "{\"0x10\": \"v\"}");
				fCheckKey("ExplicitNextLine", "?\n  0x1F\n: v\n", "{\"0x1F\": \"v\"}");
				fCheckKey("ExplicitAfterComment", "? # c\n  0x1F\n: v\n", "{\"0x1F\": \"v\"}");
				fCheckKey("ExplicitOutOfRange", "? 0xFFFFFFFFFFFFFFFFFF\n: v\n", "{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}");
				fCheckKey("ExplicitWithoutValue", "? 0x1F\n", "{\"0x1F\": null}");
				fCheckKey("Pair", "[0x1F: 0x1F, 0x1F]", "[{\"0x1F\": 31}, 31]");
				fCheckKey("PairAnchor", "[&a 0x1F: v, *a]", "[{\"0x1F\": \"v\"}, 31]");
				fCheckKey("PairOutOfRange", "[0xFFFFFFFFFFFFFFFFFF: v]", "[{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}]");
				fCheckKey("ExplicitPair", "[? 0x1F\n : 0o17, ? 0o17]", "[{\"0x1F\": 15}, {\"0o17\": null}]");
				fCheckKey("FlowMappingAnchor", "{&a 0x1F: 0x1F, b: *a}", "{\"0x1F\": 31, \"b\": 31}");
				fCheckKey("BlockMappingAnchor", "&a 0x1F: v\nb: *a\n", "{\"0x1F\": \"v\", \"b\": 31}");
				fCheckKey("ExplicitKeyAnchor", "? &a 0x1F\n: *a\n", "{\"0x1F\": 31}");
				fCheckKey("ExplicitKeyAnchorNextLine", "? &a\n  0x1F\n: *a\n", "{\"0x1F\": 31}");
				fCheckKey("ExplicitPairAnchor", "[? &a\n 0x1F : *a]", "[{\"0x1F\": 31}]");
				fCheckKey("QuotedKeyAnchor", "&a \"0x1F\": *a\n", "{\"0x1F\": \"0x1F\"}");
				fCheckKey("OutOfRangeAnchor", "&a 0xFFFFFFFFFFFFFFFFFF: v\n", "{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}");
				fCheckKey("FlowMappingOutOfRangeAnchor", "{&a 0xFFFFFFFFFFFFFFFFFF: v}", "{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}");
				fCheckKey("PairOutOfRangeAnchor", "[&a 0xFFFFFFFFFFFFFFFFFF: v]", "[{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}]");
				fCheckKey("ExplicitOutOfRangeAnchor", "? &a 0xFFFFFFFFFFFFFFFFFF\n: v\n", "{\"0xFFFFFFFFFFFFFFFFFF\": \"v\"}");
				fCheckKey("OutOfRangeAnchorInKey", "- &a 0xFFFFFFFFFFFFFFFFFF: 1\n- *a : 2\n", "[{\"0xFFFFFFFFFFFFFFFFFF\": 1}, {\"0xFFFFFFFFFFFFFFFFFF\": 2}]");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("&a 0xFFFFFFFFFFFFFFFFFF: v\nb: *a\n"), fs_MakeParseException("YAML integer out of range", 2, 6, 33));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[&a 0xFFFFFFFFFFFFFFFFFF: v, *a]"), fs_MakeParseException("YAML integer out of range", 1, 32, 31));
				DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlOutOfRangeAsFloat>("&a 0x10000000000000000: v\nb: *a\n")["b"].f_Float(), ==, 18446744073709551616.0);
				fCheckKey("StringKeyAnchor", "&a foo: *a\n", "{\"foo\": \"foo\"}");
				fCheckKey
					(
						"KeyAnchorInKeys"
						, "- &a 0x1F: 1\n- *a : 2\n- {*a : 3}\n- [*a : 4]\n- ? *a\n  : 5\n- [? *a : 6]\n"
						, "[{\"0x1F\": 1}, {\"0x1F\": 2}, {\"0x1F\": 3}, [{\"0x1F\": 4}], {\"0x1F\": 5}, [{\"0x1F\": 6}]]"
					)
				;
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("? 31\n: v\n"), fs_MakeParseException("YAML mapping key must be a string", 1, 3, 2));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Keys.f_ToStringYaml()), ==, Keys);

				auto Strings = CJsonWithoutMeta::fs_FromString("[\"0x1F\", \"0o17\"]");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Strings.f_ToStringYaml()), ==, Strings);
			};

			DMibTestCategory("LineCommentWrittenOnce")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Value)
					{
						DMibTestPath(_Case);
						auto Generated = _Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find("# c"), >=, 0);
						DMibExpect(Generated.f_Find("# c"), ==, Generated.f_FindReverse("# c"));

						auto Reparsed = tf_CJson::fs_FromStringYaml(Generated);
						DMibExpect(Reparsed, ==, _Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
					}
				;

				fCheck("SequenceString", CJsonWithMeta::fs_FromStringYaml("- \"a\\nb\" # c\n"));
				fCheck("MappingString", CJsonWithMeta::fs_FromStringYaml("x: \"a\\nb\" # c\n"));
				fCheck("SequenceCollection", CJsonWithMeta::fs_FromStringYaml("- # c\n  a: 1\n"));
				fCheck("SequenceBinary", CEJsonWithMeta::fs_FromStringYaml("- !!binary | # c\n  AAEC\n"));
				fCheck("MappingBinary", CEJsonWithMeta::fs_FromStringYaml("x: !!binary | # c\n  AAEC\n"));
				fCheck("SequenceUserType", CEJsonWithMeta::fs_FromStringYaml("- !t # c\n  a: 1\n"));
			};

			DMibTestCategory("RootWithoutIndentationIndicator")
			{
				auto fCheck = [&](NStr::CStr const &_Case, CJsonWithMeta const &_Value, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);
						DMibExpect(_Value.f_ToStringYaml(), ==, _Expected);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(_Expected), ==, _Value);
					}
				;

				fCheck("NeedsIndicator", CJsonWithMeta::fs_FromStringYaml("--- |1\n x\n"), "\" x\\n\"\n");
				fCheck("EmptyBeforeComment", CJsonWithMeta::fs_FromStringYaml("--- |2\n# c\n"), "\"\"\n# c\n");
				fCheck("RecordedIndicator", CJsonWithMeta::fs_FromStringYaml("--- |3\n  x\n"), "|\n  x\n");
				DMibExpect(CJsonWithoutMeta::fs_FromString("\" x\\n--- y\"").f_ToStringYaml(), ==, "\" x\\n--- y\"\n");
			};

			DMibTestCategory("CommentAfterEmptyBlockScalar")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("a: |-\n# c\nb: 1\n");
				DMibExpect(Value.f_ToStringYaml(), ==, "a: \"\"\n# c\nb: 1\n");
			};

			DMibTestCategory("UnprintableCharactersWritten")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Text, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);

						for (auto Style : {EYamlScalarStyle_Plain, EYamlScalarStyle_SingleQuoted, EYamlScalarStyle_Literal})
						{
							DMibTestPath("Style{}"_f << umint(Style));
							CJsonWithMeta Value(_Text);
							Value.f_Yaml().f_SetScalarStyle(Style);
							DMibExpect(Value.f_ToStringYamlFlow(), ==, _Expected);
							DMibExpect(Value.f_ToStringYaml(), ==, _Expected + "\n");
							DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(_Expected), ==, Value);
						}
					}
				;

				fCheck("C0", "a\x01", "\"a\\x01\"");
				fCheck("C1", "a\u0080", "\"a\\x80\"");
				fCheck("NonCharacter", "a\uFFFF" "b", "\"a\\uffffb\"");
				fCheck("ByteOrderMark", "\uFEFF" "a", "\"\\ufeffa\"");

				NStr::CStr Printable = "\u00A9 \u0085 \uFF01 \uFFFD";
				DMibExpect(CJsonWithoutMeta(Printable).f_ToStringYamlFlow(), ==, Printable);
			};

			DMibTestCategory("NonSpecificTagWithPrimaryHandle")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("%TAG ! tag:example.com,2000:\n---\n- ! 12\n");
				DMibExpect(Value, ==, CJsonWithMeta::fs_FromString("[\"12\"]"));
				DMibExpect(Value.f_ToStringYaml().f_Find("- ! 12"), >=, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("!<!> a"), fs_MakeParseException("Write the non-specific YAML tag as '!'", 1, 1, 0));
			};

			DMibTestCategory("PropertiesAndAliasAfterTab")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Json)
					{
						DMibTestPath(_Case);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(_Yaml), ==, CJsonWithoutMeta::fs_FromString(_Json));
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(_Yaml), ==, CJsonWithMeta::fs_FromString(_Json));
					}
				;

				fCheck("Alias", "x: &x 1\na:\n \t*x\n", "{\"x\": 1, \"a\": 1}");
				fCheck("Tag", "a:\n \t!!int 5\n", "{\"a\": 5}");
				fCheck("Anchor", "a:\n \t&x foo\nb: *x\n", "{\"a\": \"foo\", \"b\": \"foo\"}");
				fCheck("SequenceEntry", "-\n \t!!str 5\n", "[\"5\"]");
				fCheck("ExplicitKeyAndValue", "?\n \t&x k\n:\n \t*x\n", "{\"k\": \"k\"}");
				fCheck("AfterProperties", "a: !!str\n \t&x 5\nb: *x\n", "{\"a\": \"5\", \"b\": \"5\"}");
				fCheck("LiteralAndFlow", "a:\n \t|\n  x\nb:\n \t[1]\n", "{\"a\": \"x\\n\", \"b\": [1]}");
			};

			DMibTestCategory("ValueDirectlyAfterFlowKey")
			{
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("[&a x, {*a :b}]"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("[&a x, [*a :b]]"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("[&a x, [? *a :b]]"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("[? a # c\n :b]"), NStr::CExceptionParse);
				DMibExpect
					(
						CJsonWithoutMeta::fs_FromStringYaml("[&a x, {*a : b}, [*a : b], {\"c\":b}, ['c':b], [&d \"c\":b]]")
						, ==
						, CJsonWithoutMeta::fs_FromString("[\"x\", {\"x\": \"b\"}, [{\"x\": \"b\"}], {\"c\": \"b\"}, [{\"c\": \"b\"}], [{\"c\": \"b\"}]]")
					)
				;
			};

			DMibTestCategory("TagHandlesAndDirectives")
			{
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYaml("%TAG !e! tag:a,2000:\n%TAG !e! tag:b,2000:\n--- 1\n")
						, fs_MakeParseException("YAML tag handle already declared by %TAG", 2, 1, 21)
					)
				;
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e_x! tag:a,2000:\n--- 1\n"), fs_MakeParseException("Invalid YAML %TAG directive", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e.x! tag:a,2000:\n--- 1\n"), fs_MakeParseException("Invalid YAML %TAG directive", 1, 1, 0));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e-1! tag:a,2000:\n%TAG !! tag:b,2000:\n--- !e-1!x 1\n").f_Integer(), ==, 1);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("  %YAML 1.2\n--- 1\n"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("!<tag:a b> 1\n"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("!<tag:a\nb> 1\n"), NStr::CExceptionParse);
			};

			DMibTestCategory("TagEscapes")
			{
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml("%TAG !e! tag:example.com,2000:app/\n---\n!e!tag%21 1\n").f_UserType().m_Type, ==, "tag:example.com,2000:app/tag!");
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("!a%2Cb v").f_UserType().m_Type, ==, "a,b");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("!a%2 v"), fs_MakeParseException("Expected two hex digits after '%' in YAML tag or prefix", 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("!a% v"), fs_MakeParseException("Expected two hex digits after '%' in YAML tag or prefix", 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("!a%00 v"), fs_MakeParseException("Null characters not supported in this implementation", 1, 3, 2));
			};

			DMibTestCategory("UserTypeNames")
			{
				auto fCheck = [&]<typename tf_CJson>(tf_CJson const &_TypeOnly, NStr::CStr const &_Case, NStr::CStr const &_Name, NStr::CStr const &_Tag)
					{
						DMibTestPath(_Case);

						tf_CJson Value;
						Value.f_UserType().m_Type = _Name;
						Value.f_UserType().m_Value = "v";
						DMibExpectTrue(Value.f_ToStringYamlFlow().f_StartsWith(_Tag + " "));
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);

						tf_CJson Outer(EEJsonType_Array);
						Outer.f_Insert(Value);
						DMibExpect(tf_CJson::fs_FromStringYaml(Outer.f_ToStringYaml()), ==, Outer);

						auto Handle = tf_CJson::fs_FromStringYaml
							(
								"%TAG ! tag:a,2000:\n--- !<" + _Tag.f_Extract(_Tag.f_StartsWith("!<") ? 2 : 0) + (_Tag.f_StartsWith("!<") ? "" : ">") + " v\n"
							)
						;
						DMibExpect(Handle.f_UserType().m_Type, ==, _Name);
						DMibExpect(tf_CJson::fs_FromStringYaml(Handle.f_ToStringYaml()).f_UserType().m_Type, ==, _Name);
					}
				;
				auto fCheckBoth = [&](NStr::CStr const &_Case, NStr::CStr const &_Name, NStr::CStr const &_Tag)
					{
						fCheck(CEJsonWithoutMeta(), _Case, _Name, _Tag);
						fCheck(CEJsonWithMeta(), _Case + "Metadata", _Name, _Tag);
					}
				;

				fCheckBoth("Plain", "Thing", "!Thing");
				fCheckBoth("Comma", "a,b", "!a%2cb");
				fCheckBoth("ExclamationComma", "!a,b", "!%21a%2cb");
				fCheckBoth("Exclamation", "!", "!%21");
				fCheckBoth("ExclamationName", "!a", "!%21a");
				fCheckBoth("Space", "a b", "!a%20b");
				fCheckBoth("Percent", "50%", "!50%25");
				fCheckBoth("Unicode", "\u00E5", "!%c3%a5");
				fCheckBoth("Brackets", "a<b>[c]", "!a%3cb%3e%5bc%5d");
				fCheckBoth("Colon", "a:b", "!<a:b>");
				fCheckBoth("ColonSpace", "tag:a b", "!<tag:a%20b>");
				fCheckBoth("Global", "tag:foo,2024:Bar", "!<tag:foo,2024:Bar>");
				fCheckBoth("LocalColon", "!a:b", "!a:b");
			};

			DMibTestCategory("TaggedNull")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Value)
					{
						DMibTestPath(_Case);
						DMibExpect(tf_CJson::fs_FromStringYaml(_Value.f_ToStringYaml()), ==, _Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(_Value.f_ToStringYamlFlow()), ==, _Value);
					}
				;

				fCheck("Json", CJsonWithMeta::fs_FromStringYaml("- !t\n- a: !t &x\n  b: !!null\n"));
				fCheck("EJson", CEJsonWithMeta::fs_FromStringYaml("- !t\n- a: !t &x\n  b: !<tag:x>\n"));
				fCheck("EJsonWithoutMetadata", CEJsonWithoutMeta::fs_FromStringYaml("- !t\n- a: !t\n"));
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("- !t\n").f_ToStringYaml(), ==, "- !t\n");
			};

			DMibTestCategory("NonSpecificTagKept")
			{
				auto Value = CEJsonWithMeta::fs_FromStringYaml("- ! 12\n- ! [1]\n");
				DMibExpect(Value.f_ToStringYaml(), ==, "- ! 12\n- ! [1]\n");

				Value[0] = 5;
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml())[0].f_IsInteger(), ==, true);
			};

			DMibTestCategory("OutOfRangeIntegers")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("id: 0xFFFFFFFFFFFFFFFF\n"), fs_MakeParseException("YAML integer out of range", 1, 5, 4));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("- 1\n- 18446744073709551615\n"), fs_MakeParseException("YAML integer out of range", 2, 3, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[0o7777777777777777777777]"), fs_MakeParseException("YAML integer out of range", 1, 2, 1));

				auto Unsigned = CJsonWithoutMeta::template fs_FromStringYaml<CYamlUnsignedAsSigned>
					(
						"[0xFFFFFFFFFFFFFFFF, 18446744073709551615, 0o1777777777777777777777, !!int 18446744073709551615, 0x7FFFFFFFFFFFFFFF, -5]"
					)
				;
				DMibExpect(Unsigned, ==, CJsonWithoutMeta::fs_FromString("[-1, -1, -1, -1, 9223372036854775807, -5]"));
				DMibExpectException(CJsonWithoutMeta::template fs_FromStringYaml<CYamlUnsignedAsSigned>("18446744073709551616"), fs_MakeParseException("YAML integer out of range", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::template fs_FromStringYaml<CYamlUnsignedAsSigned>("-9223372036854775809"), fs_MakeParseException("YAML integer out of range", 1, 1, 0));

				auto Float = CJsonWithoutMeta::template fs_FromStringYaml<CYamlOutOfRangeAsFloat>
					(
						"[18446744073709551615, 18446744073709551616, 0x10000000000000000, 0o2000000000000000000000, -18446744073709551616, !!int 0x10000000000000000]"
					)
				;
				DMibExpect(Float[0].f_Integer(), ==, -1);
				for (umint iFloat = 1; iFloat < 6; ++iFloat)
				{
					DMibTestPath("Float{}"_f << iFloat);
					DMibExpect(Float[iFloat].f_Float(), ==, iFloat == 4 ? -18446744073709551616.0 : 18446744073709551616.0);
				}

				DMibExpectException(CJsonWithoutMeta::template fs_FromStringYaml<CYamlOutOfRangeAsFloat>("!!int abc"), DMibErrorInstance("Invalid YAML !!int scalar"));
			};

			DMibTestCategory("OutOfRangeTaggedInteger")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, uint32 _Line, uint32 _Column, uint32 _Character)
					{
						DMibTestPath(_Case);
						DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(_Yaml), fs_MakeParseException("YAML integer out of range", _Line, _Column, _Character));
					}
				;

				fCheck("Block", "a: !!int 18446744073709551616\n", 1, 10, 9);
				fCheck("Quoted", "- !!int '18446744073709551616'\n", 1, 9, 8);
				fCheck("NextLine", "a: !!int\n  18446744073709551616\n", 2, 3, 11);
				fCheck("Flow", "[!!int 18446744073709551616]", 1, 8, 7);
				fCheck("RootNextLine", "--- !!int\n18446744073709551616\n", 2, 1, 10);
			};

			DMibTestCategory("TagUriCharacters")
			{
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("!<x:-1;/?:@&=+$,_.!~*'()[]#%7B> v").f_UserType().m_Type, ==, "x:-1;/?:@&=+$,_.!~*'()[]#{");
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("%TAG !e! x:[!,]\n---\n!e!y v").f_UserType().m_Type, ==, "x:[!,]y");

				for (auto pCharacter : {"{", "}", "\"", "\\", "^", "|", "<", "`", "\xc3\xa5"})
				{
					DMibTestPath(NStr::CStr("Character ") + pCharacter);
					DMibExpectException
						(
							CEJsonWithoutMeta::fs_FromStringYaml(NStr::CStr("!<a") + pCharacter + "b> v")
							, fs_MakeParseException("Missing closing > for YAML verbatim tag", 1, 1, 0)
						)
					;
					DMibExpectException
						(
							CEJsonWithoutMeta::fs_FromStringYaml(NStr::CStr("%TAG !e! x") + pCharacter + "y\n---\nv")
							, fs_MakeParseException("Invalid YAML %TAG directive", 1, 1, 0)
						)
					;

					CEJsonWithMeta Value;
					Value.f_UserType().m_Type = NStr::CStr("x:") + pCharacter;
					Value.f_UserType().m_Value = "v";
					DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
				}
			};

			DMibTestCategory("TagPrefixEscapes")
			{
				auto Value = CEJsonWithMeta::fs_FromStringYaml("%TAG !e! tag:a%2Cb%20:\n---\n!e!x v\n");
				DMibExpect(Value.f_UserType().m_Type, ==, "tag:a,b :x");
				DMibExpect(Value.f_ToStringYaml(), ==, "%TAG !e! tag:a,b%20:\n---\n!e!x v\n");
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("!<tag:a,b%20:x> v").f_UserType().m_Type, ==, "tag:a,b :x");
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYaml("%TAG !e! tag:a%2:\n--- 1\n")
						, fs_MakeParseException("Expected two hex digits after '%' in YAML tag or prefix", 1, 15, 14)
					)
				;
			};

			DMibTestCategory("UserTypeWithoutName")
			{
				CEJsonWithMeta Value;
				Value.f_UserType().m_Value = "v";
				DMibExpectException(Value.f_ToStringYaml(), DMibErrorInstance("YAML requires a nonempty user type name"));
				DMibExpectException(Value.f_ToStringYamlFlow(), DMibErrorInstance("YAML requires a nonempty user type name"));
			};

			DMibTestCategory("UserTypeWithNullPayload")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						auto Value = CEJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value.f_ToStringYaml(), ==, _Yaml);
						DMibExpect(Value.f_ToStringYamlFlow().f_Find(" ,"), <, 0);
						DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				fCheck("Verbatim", "- !<x:y> # c\n- !<x:y>\n- 1\n");
				fCheck("Core", "- !!foo # c\n- !!foo\n- 1\n");
				fCheck("Local", "- !foo # c\n- !foo\n- 1\n");
				fCheck("Handle", "%TAG !e! tag:a:\n---\n- !e!x # c\n- !e!x\n- 1\n");
				fCheck("Mapping", "a: !<x:y> # c\nb: !<x:y> &a # c\nc: !<x:y>\n");

				auto fCheckConstructed = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty)
					{
						DMibTestPath(_Case);
						tf_CJson Value = _Empty;
						Value["a"].f_UserType().m_Type = "t";
						Value["a"].f_UserType().m_Value = nullptr;
						Value["b"] = Value["a"];
						DMibExpect(Value.f_ToStringYaml(), ==, "a: !t\nb: !t\n");
						DMibExpect(tf_CJson::fs_FromStringYaml("a: !t\nb: !t\n"), ==, Value);
						DMibExpect(Value.f_ToStringYamlFlow(), ==, "{a: !t, b: !t}");
						DMibExpect(tf_CJson::fs_FromStringYamlFlow("{a: !t, b: !t}"), ==, Value);
					}
				;

				fCheckConstructed("ConstructedWithMetadata", CEJsonWithMeta(EJsonType_Object));
				fCheckConstructed("ConstructedWithoutMetadata", CEJsonWithoutMeta(EJsonType_Object));
			};

			DMibTestCategory("KeepWhiteSpaceAtEndOfInput")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |+\n  x\n  ")["a"].f_String(), ==, "x\n\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |+\n  x\n\n ")["a"].f_String(), ==, "x\n\n\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- |+\n\n   ")[0].f_String(), ==, "\n\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("- |+\n   ")[0].f_String(), ==, "\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: |+\n  x\n  \n")["a"].f_String(), ==, "x\n\n");
			};

			DMibTestCategory("UserTypeTrailingCommentOnce")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						auto Value = CEJsonWithMeta::fs_FromStringYaml(_Yaml);
						auto Generated = Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find("# t"), >=, 0);
						DMibExpect(Generated.f_Find("# t"), ==, Generated.f_FindReverse("# t"));

						auto Reparsed = CEJsonWithMeta::fs_FromStringYaml(Generated);
						DMibExpect(Reparsed, ==, Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
					}
				;

				fCheck("Sequence", "- !t\n  a: 1\n# t\n\n- 2\n");
				fCheck("Mapping", "x:\n  !t\n    a: 1\n# t\n\ny: 2\n");
				fCheck("Root", "!t\n  a: 1\n# t\n");
			};

			DMibTestCategory("BlockUserTypeProperties")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);
						auto Value = CEJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value.f_ToStringYaml(), ==, _Expected);

						auto Reparsed = CEJsonWithMeta::fs_FromStringYaml(_Expected);
						DMibExpect(Reparsed, ==, Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, _Expected);
					}
				;

				fCheck("MappingValue", "x: !t &a\n  b: 1\ny: *a\n", "x: !t &a\n  b: 1\ny: *a\n");
				fCheck("SequenceEntry", "- !t &a\n  b: 1\n- *a\n", "-\n  !t &a\n    b: 1\n- *a\n");
				fCheck("Root", "--- !t &u\nb: 1\n", "!t &u\n  b: 1\n");
				fCheck("KeyComment", "key: # c\n  !t &a\n  - 1\nz: *a\n", "key: # c\n  !t &a\n  - 1\nz: *a\n");
				fCheck("ExplicitKeyComment", "? key # c\n: !t &a\n  a: 1\nz: *a\n", "key: # c\n  !t &a\n    a: 1\nz: *a\n");

				auto Assigned = CEJsonWithMeta::fs_FromStringYaml("key: # c\n  1\nother: !t\n  a: 1\n");
				Assigned["key"] = Assigned["other"];
				DMibExpect(Assigned.f_ToStringYaml(), ==, "key: # c\n  !t\n    a: 1\nother: !t\n  a: 1\n");
			};

			DMibTestCategory("AliasDirectlyAfterAnchor")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Before)
					{
						DMibTestPath(_Case);
						auto Yaml = _Before + "l:\n  - &x 1\n  - *x\n&k m: *k\n";
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Yaml).f_ToStringYaml(), ==, Yaml);
					}
				;

				fCheck("BlockUserType", "k: !t\n  a: 1\n");
				fCheck("NullUserType", "k: !t\n");
				fCheck("BlockScalar", "k: |\n  text\n");
				fCheck("AliasOfCollection", "k: &a {b: 1, c: 2}\nk2: *a\n");

				auto Moved = CEJsonWithMeta::fs_FromStringYaml("- 0\n- &x 1\n- *x\n");
				Moved[0] = Moved[2];
				DMibExpect(Moved.f_ToStringYaml(), ==, "- 1\n- &x 1\n- *x\n");
			};

			DMibTestCategory("AliasOfAnchorInAliasedValue")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty, NStr::CStr const &_Block, NStr::CStr const &_Flow)
					{
						DMibTestPath("{} {}"_f << _Case << _Block);
						auto Value = tf_CJson::fs_FromStringYaml(_Block);
						DMibExpect(Value.f_ToStringYaml(), ==, _Block);
						DMibExpect(Value.f_ToStringYamlFlow(), ==, _Flow);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(_Flow), ==, Value);
					}
				;

				// Copying the nested anchor into the alias would create a second definition and force later aliases to be expanded.
				fCheck("Json", CJsonWithMeta(), "a: &x\n  b: &y 1\nc: *x\nd: *y\n", "{a: &x {b: &y 1}, c: *x, d: *y}");
				fCheck("EJson", CEJsonWithMeta(), "a: &x\n  b: &y 1\nc: *x\nd: *y\n", "{a: &x {b: &y 1}, c: *x, d: *y}");
				fCheck("Json", CJsonWithMeta(), "a: &x\n  &y b: 1\nc: *x\nd: *y\n", "{a: &x {&y b: 1}, c: *x, d: *y}");
				fCheck("EJson", CEJsonWithMeta(), "a: !t &x\n  b: &y 1\nc: *x\nd: *y\n", "{a: !t &x {b: &y 1}, c: *x, d: *y}");

				auto Changed = CJsonWithMeta::fs_FromStringYaml("a: &x\n  b: &y 1\nc: *x\nd: *y\n");
				Changed["c"]["e"] = 2;
				DMibExpect(Changed.f_ToStringYaml(), ==, "a: &x\n  b: &y 1\nc: {b: 1, e: 2}\nd: *y\n");
				DMibExpect(Changed.f_ToStringYamlFlow(), ==, "{a: &x {b: &y 1}, c: {b: 1, e: 2}, d: *y}");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Changed.f_ToStringYaml()), ==, Changed);
			};

			DMibTestCategory("InvalidNamesFromCode")
			{
				auto AnchorError = DMibErrorInstance("Invalid character in YAML anchor name");
				for (NStr::CStr const &Name : {"a b", "a,b", "a]", "a}", "[a", "a\tb", "a\nb", "a\x01", "a\x7f", "a\xc2\x80", "a\xef\xbb\xbf", "a\x80"})
				{
					DMibTestPath("Anchor {}"_f << Name);
					CJsonWithMeta Value;
					Value["k"] = "x";
					Value["k"].f_Yaml().f_SetAnchor(fg_TempCopy(Name));
					DMibExpectException(Value.f_ToStringYaml(), AnchorError);
					DMibExpectException(Value.f_ToStringYamlFlow(), AnchorError);

					CJsonWithMeta Key;
					Key["k"] = "x";
					(*Key.f_Object().f_OrderedIterator()).f_KeyYaml().f_SetAnchor(fg_TempCopy(Name));
					DMibExpectException(Key.f_ToStringYaml(), AnchorError);
					DMibExpectException(Key.f_ToStringYamlFlow(), AnchorError);

					CJsonWithMeta Alias;
					Alias["k"] = "x";
					Alias["k"].f_Yaml().f_SetAlias(fg_TempCopy(Name));
					DMibExpect(Alias.f_ToStringYaml().f_FindChar('*'), <, 0);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Alias.f_ToStringYaml()), ==, Alias);
					DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Alias.f_ToStringYamlFlow()), ==, Alias);
				}

				for (NStr::CStr const &Name : {"a", "a:b", "&*!", "\xc3\xa5", "a#"})
				{
					DMibTestPath("Valid anchor {}"_f << Name);
					CJsonWithMeta Value;
					Value["k"] = "x";
					Value["k"].f_Yaml().f_SetAnchor(fg_TempCopy(Name));
					Value["l"] = "x";
					Value["l"].f_Yaml().f_SetAlias(fg_TempCopy(Name));
					NStr::CStr Expected = "k: &{} \"x\"\nl: *{}\n"_f << Name << Name;
					DMibExpect(Value.f_ToStringYaml(), ==, Expected);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Expected), ==, Value);
					DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
				}

				auto HandleError = DMibErrorInstance("A YAML %TAG directive requires a valid handle and a nonempty prefix");
				for (NStr::CStr const &Handle : {"", "a", "!a", "a!", "!a b!", "!a_b!", "!!!", "!a!b!", "!\xc3\xa5!"})
				{
					DMibTestPath("Handle {}"_f << Handle);
					CJsonWithMeta Value;
					Value["k"] = "x";
					Value.f_Yaml().f_DocumentTagHandles()[Handle] = "tag:x:";
					DMibExpectException(Value.f_ToStringYaml(), HandleError);
					DMibExpectException(Value.f_ToStringYamlFlow(), HandleError);
				}

				for (NStr::CStr const &Handle : {"!", "!!", "!a-1!"})
				{
					DMibTestPath("Valid handle {}"_f << Handle);
					CJsonWithMeta Value;
					Value["k"] = "x";
					Value.f_Yaml().f_DocumentTagHandles()[Handle] = "tag:x:";
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);

					Value.f_Yaml().f_DocumentTagHandles()[Handle] = "";
					DMibExpectException(Value.f_ToStringYaml(), HandleError);
				}

				auto fCheckKeyTag = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty, NStr::CStr const &_Key, NStr::CStr const &_Tag, bool _bWritten)
					{
						DMibTestPath("Key {} {} {}"_f << _Type << _Key << _Tag);
						tf_CJson Value = _Empty;
						Value[_Key] = 1;
						auto iMember = Value.f_Object().f_OrderedIterator();
						iMember->f_KeyYaml().f_SetTag("!!", fg_TempCopy(_Tag), "tag:yaml.org,2002:" + _Tag);
						iMember->f_KeyYaml().f_SetScalarStyle(EYamlScalarStyle_Plain);
						DMibExpect(Value.f_ToStringYaml().f_Find("!!" + _Tag) >= 0, ==, _bWritten);
						DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				for (NStr::CStr const &Tag : {"int", "float", "bool", "null", "seq", "map", "binary", "timestamp", "str", "foo"})
				{
					for (NStr::CStr const &Key : {"abc", "5", "true", "null"})
					{
						bool bWritten = Tag == "str" || Tag == "foo";
						fCheckKeyTag("Json", CJsonWithMeta(), Key, Tag, bWritten);
						fCheckKeyTag("EJson", CEJsonWithMeta(), Key, Tag, bWritten);
					}
				}

				auto fCheckTag = [&](NStr::CStr const &_Handle, NStr::CStr const &_Suffix, NStr::CStr const &_Resolved, NStr::CStr const &_Expected)
					{
						DMibTestPath("Tag {} {} {}"_f << _Handle << _Suffix << _Resolved);
						CJsonWithMeta Value;
						Value["k"] = "x";
						Value["k"].f_Yaml().f_SetTag(fg_TempCopy(_Handle), fg_TempCopy(_Suffix), fg_TempCopy(_Resolved));
						Value.f_Object().f_OrderedIterator()->f_KeyYaml().f_SetTag(fg_TempCopy(_Handle), fg_TempCopy(_Suffix), fg_TempCopy(_Resolved));
						DMibExpect(Value.f_ToStringYaml(), ==, _Expected);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(_Expected), ==, Value);
						DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				fCheckTag("!!", "", "", "k: \"x\"\n");
				fCheckTag("!e!", "t", "", "k: \"x\"\n");
				fCheckTag("!!", "", "tag:yaml.org,2002:", "!<tag:yaml.org,2002:> k: !<tag:yaml.org,2002:> \"x\"\n");
				fCheckTag("!e!", "t", "tag:x:t", "!<tag:x:t> k: !<tag:x:t> \"x\"\n");
			};

			DMibTestCategory("DirectiveWithoutName")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%\n--- a\n"), fs_MakeParseException("Expected a YAML directive name after '%'", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("% foo\n--- a\n"), fs_MakeParseException("Expected a YAML directive name after '%'", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%FOO\n%\tTAG\n--- a\n"), fs_MakeParseException("Expected a YAML directive name after '%'", 2, 1, 5));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("%FOO bar\n--- a\n").f_String(), ==, "a");
			};

			DMibTestCategory("ControlCharacterInQuotedScalar")
			{
				// Encountering a byte allowed only inside quotes must not disable checks for subsequent control characters.
				umint iAllowed = 0;
				for (NStr::CStr const &Allowed : {"", "\x7f", "\xc2\x80", "\xef\xbb\xbf", "\xef\xbf\xbe", "\xef\xbf\xbf", "\x80", "\xc3"})
				{
					for (NStr::CStr const &Quote : {"\"", "'"})
					{
						DMibTestPath("After kind {} in {}"_f << iAllowed << Quote);
						NStr::CStr Before = "a: " + Quote + Allowed;
						auto pError = "Unescaped control character in YAML";
						umint iCharacter = Before.f_GetLen();
						for (NStr::CStr const &Control : {"\x01", "\x1f"})
						{
							DMibTestPath("Control {}"_f << uint32(Control[0]));
							DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(Before + Control + Quote + "\n"), fs_MakeParseException(pError, 1, iCharacter + 1, iCharacter));
							DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(Before + "b" + Control + Quote + "\n"), fs_MakeParseException(pError, 1, iCharacter + 2, iCharacter + 1));
						}

						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Before + "\tb" + Quote + "\n")["a"].f_String(), ==, Allowed + "\tb");
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Before + "c\n  b" + Quote + "\n")["a"].f_String(), ==, Allowed + "c b");
					}
					++iAllowed;
				}
			};

			DMibTestCategory("BlockCollectionWithOutdatedTag")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml, NStr::CStr const &_Tagged, NStr::CStr const &_Outdated)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(Value.f_ToStringYaml(), ==, _Tagged);

						Value["a"].f_Yaml().f_SetTag("!!", "seq", "tag:yaml.org,2002:seq");
						DMibExpect(Value.f_ToStringYaml(), ==, _Outdated);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(_Outdated), ==, Value);
					}
				;

				fCheck("Tag", "a:\n  !!map\n  b: 1\n", "a:\n  !!map\n    b: 1\n", "a:\n  b: 1\n");
				fCheck("TagAndAnchor", "a:\n  !!map &x\n  b: 1\nz: *x\n", "a:\n  !!map &x\n    b: 1\nz: *x\n", "a: &x\n  b: 1\nz: *x\n");
				fCheck("KeyComment", "a: # c\n  !!map &x\n  b: 1\nz: *x\n", "a: # c\n  !!map &x\n    b: 1\nz: *x\n", "a: # c\n  &x\n    b: 1\nz: *x\n");

				auto Root = CJsonWithMeta::fs_FromStringYaml("# lead\n--- !!map # c\nb: 1\n");
				Root.f_Yaml().f_SetTag("!!", "seq", "tag:yaml.org,2002:seq");
				DMibExpect(Root.f_ToStringYaml(), ==, "# lead\n# c\nb: 1\n");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Root.f_ToStringYaml()).f_ToStringYaml(), ==, "# lead\n# c\nb: 1\n");
			};

			DMibTestCategory("CommentBetweenKeyCommentAndValue")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(_Yaml).f_ToStringYaml(), ==, _Yaml);
					}
				;

				fCheck("Null", "key: # c\n  # note\nother: 1\n");
				fCheck("Scalar", "key: # c\n  # note\n  value\n");
				fCheck("BlockScalar", "key: # c\n  # note\n  |\n    text\n");
				fCheck("UserType", "key: # c\n  # note\n  !t\n    a: 1\n");
				fCheck("LeadingComment", "# lead\nkey: # c\n  # note\n\n  # more\n  value\nother: 1\n");

				auto Changed = CJsonWithMeta::fs_FromStringYaml("key: # c\n  # note\n  true\n");
				Changed["key"] = false;
				DMibExpect(Changed.f_ToStringYaml(), ==, "key: # c\n  # note\n  false\n");

				auto Empty = CJsonWithMeta::fs_FromStringYaml("a:\n  key: # c\n    # note\n  other: 1\n");
				DMibExpect(Empty.f_ToStringYaml(" "), ==, "a:\n key: # c\n   # note\n other: 1\n");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Empty.f_ToStringYaml(" ")).f_ToStringYaml(" "), ==, Empty.f_ToStringYaml(" "));
			};

			DMibTestCategory("LongKeys")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty, NStr::CStr const &_Character, umint _nCharacters, bool _bExplicit)
					{
						DMibTestPath(_Case);
						NStr::CStr Key;
						for (umint iCharacter = 0; iCharacter < _nCharacters; ++iCharacter)
							Key += _Character;

						tf_CJson Value = _Empty;
						Value["a"][Key]["b"] = 1;
						Value["a"]["c"] = "d";

						auto Block = Value.f_ToStringYaml();
						DMibExpect(Block.f_Find("\n  ? ") >= 0, ==, _bExplicit);
						DMibExpect(Block.f_Find("\n  :\n    b: 1\n") >= 0, ==, _bExplicit);
						DMibExpect(tf_CJson::fs_FromStringYaml(Block), ==, Value);

						auto Flow = Value.f_ToStringYamlFlow();
						DMibExpect(Flow.f_Find("? ") >= 0, ==, _bExplicit);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Flow), ==, Value);
					}
				;

				fCheck("Long", CJsonWithoutMeta(EJsonType_Object), "x", 1025, true);
				fCheck("LongWithMetadata", CJsonWithMeta(EJsonType_Object), "x", 1025, true);
				fCheck("LongEscaped", CJsonWithoutMeta(EJsonType_Object), "\"", 600, true);
				fCheck("BelowLimit", CJsonWithMeta(EJsonType_Object), "x", 1000, false);
				fCheck("BelowLimitInCharacters", CJsonWithoutMeta(EJsonType_Object), "\xc3\xa5", 1000, false);

				NStr::CStr LongName;
				for (umint iCharacter = 0; iCharacter < 1025; ++iCharacter)
					LongName += "x";

				auto Commented = CJsonWithMeta::fs_FromStringYaml("# lead\n&a k: # c\n  v\nz: *a\n");
				auto Text = Commented.f_ToStringYaml().f_Replace("&a k:", "? &a " + LongName + "\n:");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Text).f_ToStringYaml(), ==, Text);
			};

			DMibTestCategory("TaggedKeyForms")
			{
				auto fCheck = [&](NStr::CStr const &_Text, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Text);

						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(_Text), ==, CJsonWithoutMeta::fs_FromString(_Expected));
						DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(_Text), ==, CEJsonWithoutMeta::fs_FromString(_Expected));

						auto Value = CEJsonWithMeta::fs_FromStringYaml(_Text);
						DMibExpect(Value, ==, CEJsonWithMeta::fs_FromString(_Expected));

						auto Written = Value.f_ToStringYaml();
						DMibExpect(Written.f_Find("!t") >= 0, ==, true)(Written);
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Written), ==, Value);
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Written).f_ToStringYaml(), ==, Written);
					}
				;

				for (NStr::CStr const &Key : {"a", "'a'", "\"a\""})
				{
					DMibTestPath(Key);
					fCheck("!t {}: 1\n"_f << Key, "{\"a\": 1}");
					fCheck("? !t {}\n: 1\n"_f << Key, "{\"a\": 1}");
					fCheck("?\n  !t\n  {}\n: 1\n"_f << Key, "{\"a\": 1}");
					fCheck("{{!t {}: 1}\n"_f << Key, "{\"a\": 1}");
					fCheck("{{? !t {} : 1}\n"_f << Key, "{\"a\": 1}");
					fCheck("[!t {}: 1]\n"_f << Key, "[{\"a\": 1}]");
					fCheck("[!t {} : 1]\n"_f << Key, "[{\"a\": 1}]");
					fCheck("[? !t {} : 1]\n"_f << Key, "[{\"a\": 1}]");
					fCheck("[? !t {}]\n"_f << Key, "[{\"a\": null}]");
				}

				fCheck("? !t |\n  a\n: 1\n", "{\"a\\n\": 1}");
				fCheck("? !t >-\n  a\n  b\n: 1\n", "{\"a b\": 1}");
				fCheck("? !t\n: 1\n", "{\"\": 1}");
				fCheck("? !t 1\n: 1\n", "{\"1\": 1}");
				fCheck("[!t : 1]\n", "[{\"\": 1}]");

				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("? \"a\"\n: !t \"b\"\n")["a"].f_UserType().m_Type, ==, "t");
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("[!t \"a\", \"b\"]").f_Array()[0].f_UserType().m_Type, ==, "t");
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("[\"a\": !t \"b\"]").f_Array()[0]["a"].f_UserType().m_Type, ==, "t");
			};

			DMibTestCategory("CustomHooks")
			{
				auto fCheck = [&](NStr::CStr const &_Text, NStr::CStr const &_Log, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Text);
						CYamlCustomHooks::ms_Log = {};
						DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlCustomHooks>(_Text), ==, CJsonWithoutMeta::fs_FromString(_Expected));
						DMibExpect(CYamlCustomHooks::ms_Log, ==, _Log);
					}
				;

				// The anchor and alias each start with the original integer. The hook increments each copy once and skips keys.
				fCheck("1\n", "<1>", "2");
				fCheck("a: 1\nb:\n  c: 2\nd:\n- 3\n-   - 4\n? e\n: 5\n", "<<1><<2>><<3><<4>>><5>>", "{\"a\": 2, \"b\": {\"c\": 3}, \"d\": [4, [5]], \"e\": 6}");
				fCheck("- a:\n   \t1\n- &a 2\n- *a\n", "<<<1>><2><2>>", "[{\"a\": 2}, 3, 3]");
				fCheck("{{a: 1, \"b\": [2, c: 3, ? d : 4]}\n"_f, "<<1><<2><<3>><<4>>>>", "{\"a\": 2, \"b\": [3, {\"c\": 4}, {\"d\": 5}]}");

				fCheck("a:\n? b\nc: # c\n? d\n: 1\n", "<<><><><1>>", "{\"a\": null, \"b\": null, \"c\": null, \"d\": 2}");
				fCheck("{a, b: , ? c}\n", "<<><><>>", "{\"a\": null, \"b\": null, \"c\": null}");
				fCheck("[? a, ? b : 1, c: ]\n", "<<<>><<1>><<>>>", "[{\"a\": null}, {\"b\": 2}, {\"c\": null}]");
				fCheck("-\n- # c\n- 1\n", "<<><><1>>", "[null, null, 2]");

				CYamlCustomHooks::ms_Log = {};
				DMibExpectExceptionType(CJsonWithoutMeta::template fs_FromStringYaml<CYamlCustomHooks>("[1, }"), NStr::CExceptionParse);
				DMibExpect(CYamlCustomHooks::ms_Log, ==, "<<1><>>");

				CJsonWithoutMeta Custom = "custom";
				DMibExpect(Custom.template f_ToStringYamlContext<CYamlCustomHooks>("  "), ==, "block");
				DMibExpect(Custom.template f_ToStringYamlContext<CYamlCustomHooks>(nullptr), ==, "flow");

				CJsonWithoutMeta Other = "other";
				DMibExpect(Other.template f_ToStringYamlContext<CYamlCustomHooks>("  "), ==, Other.f_ToStringYaml());

				auto FlowRoot = CJsonWithMeta::fs_FromStringYaml("[1, 2]");
				CYamlCustomHooks::ms_Log = {};
				DMibExpect(FlowRoot.template f_ToStringYamlContext<CYamlCustomHooks>("  "), ==, FlowRoot.f_ToStringYaml("  "));
				DMibExpect(CYamlCustomHooks::ms_Log, ==, "[flow]");
			};

			DMibTestCategory("TimestampForms")
			{
				auto fCheck = [&](NStr::CStr const &_Text, NStr::CStr const &_Written)
					{
						DMibTestPath(_Text);
						DMibExpect(fg_FormatYamlTimestamp(CEJsonWithoutMeta::fs_FromStringYaml("a: !!timestamp " + _Text + "\n")["a"].f_Date()), ==, _Written);
					}
				;

				fCheck("2001-12-14", "2001-12-14T00:00:00Z");
				fCheck("2001-1-5T10:00:00Z", "2001-01-05T10:00:00Z");
				fCheck("2001-12-5t9:00:00Z", "2001-12-05T09:00:00Z");
				fCheck("2001-1-15 10:00:00", "2001-01-15T10:00:00Z");
				fCheck("2001-12-14\t21:59:43.10Z", "2001-12-14T21:59:43.1Z");
				fCheck("2001-12-14 \t  21:59:43.10 \t Z", "2001-12-14T21:59:43.1Z");
				fCheck("2001-12-14 21:59:43.10 -5", "2001-12-15T02:59:43.1Z");
				fCheck("2001-12-14t21:59:43.10\t-05:30", "2001-12-15T03:29:43.1Z");
				fCheck("2001-12-14T21:59:43.Z", "2001-12-14T21:59:43Z");
				fCheck("2001-12-14T21:59:43.", "2001-12-14T21:59:43Z");
				fCheck("2004-2-29T00:00:00Z", "2004-02-29T00:00:00Z");
				fCheck("2001-12-14T21:59:43.+1", "2001-12-14T20:59:43Z");

				for
				(
					auto pText :
					{
						"2001-1-05"
						, "2001-01-5"
						, "2001-1-5"
						, "2001-1-5 "
						, "2001--5T10:00:00Z"
						, "2001-001-05T10:00:00Z"
						, "2001-1-005T10:00:00Z"
						, "2001-12-14T 21:59:43Z"
						, "2001-12-14T21:59:43..Z"
						, "2001-00-01"
						, "2001-13-01"
						, "2001-99-01"
						, "2001-01-00"
						, "2001-02-29"
						, "2001-04-31"
						, "2001-01-01T24:00:00Z"
						, "2001-01-01T00:60:00Z"
						, "2001-01-01T00:00:60Z"
						, "999999999999-01-01T00:00:00Z"
						, "-999999999999-01-01"
						, "2024-13-01T25:61:61Z"
						, "-7514938706-11-22T00:00:00Z"
						, "-7514938706-11-23T00:00:00+01"
						, "-7514938706-11-22T23:59:59Z"
						, "-7514938707-12-31T00:00:00Z"
						, "577039110548-10-01T07:00:15Z"
						, "577039110548-10-01T07:00:14-00:01"
						, "577039110548-10-02"
						, "577039110549-01-01"
						, "2024-01-01T00:00:00+24"
						, "2024-01-01T00:00:00-01:60"
					}
				)
				{
					DMibTestPath(pText);

					// Require a YAML diagnostic even in builds without CTime assertions.
					NStr::CStr Error;
					try
					{
						CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp \"{}\"\n"_f << pText);
					}
					catch (NException::CException const &_Exception)
					{
						Error = _Exception.f_GetErrorStr();
					}
					DMibExpect(Error.f_Find("YAML timestamp"), >=, 0)(Error);
				}
			};

			DMibTestCategory("EmptyLinesAfterKeptBlockScalar")
			{
				auto fCheck = [&](NStr::CStr const &_Case, auto const &_Value, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);
						auto Text = _Value.f_ToStringYaml();
						DMibExpect(Text, ==, _Expected);

						using CJson = NTraits::TCRemoveReferenceAndQualifiers<decltype(_Value)>;
						DMibExpect(CJson::fs_FromStringYaml(Text), ==, _Value);
						DMibExpect(CJson::fs_FromStringYaml(Text).f_ToStringYaml(), ==, Text);
					}
				;

				auto fSorted = [](NStr::CStr const &_Yaml)
					{
						return CEJsonSortedYaml::fs_FromStringYaml(_Yaml);
					}
				;

				fCheck("EmptyLine", fSorted("z: 1\n\nb: 2\na: |+\n  t\n"), "a: |+\n  t\nb: 2\nz: 1\n");
				fCheck("Comment", fSorted("z: 1\n\n\n# c\n# d\nb: 2\na: |+\n  t\n"), "a: |+\n  t\n# c\n# d\nb: 2\nz: 1\n\n\n");
				fCheck("Folded", fSorted("z: 1\n\nb: 2\na: >+\n  t\n"), "a: >+\n  t\nb: 2\nz: 1\n");
				fCheck("Nested", fSorted("z: 1\n\nb: 2\na:\n  - |+\n    t\n"), "a:\n  -\n    |+\n      t\nb: 2\nz: 1\n");
				fCheck("Clipped", fSorted("z: 1\n\nb: 2\na: |\n  t\n"), "a: |\n  t\nb: 2\nz: 1\n");

				auto Value = CJsonWithMeta::fs_FromStringYaml("a: |+\n  t\n");
				Value["b"] = 2;
				Value["b"].f_Yaml().f_SetLeadingComment("\n");
				fCheck("Added", Value, "a: |+\n  t\nb: 2\n");

				auto Root = CJsonWithMeta::fs_FromStringYaml("|+\n  t\n");
				Root.f_Yaml().f_SetTrailingComment("\n# e\n");
				fCheck("Root", Root, "|+\n  t\n# e\n");
			};

			DMibTestCategory("ErrorAfterDocumentEnd")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a:\n  b: 1\n c: \"\x7f\"\n"), fs_MakeParseException("Unexpected character after YAML document", 3, 1, 10));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...\nb: \"\x7f\"\n"), fs_MakeParseException("Unexpected character after YAML document", 3, 1, 9));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: \x7f\n...\nb: 1\n"), fs_MakeParseException("This character requires a quoted YAML scalar", 1, 4, 3));
			};

			DMibTestCategory("AliasToTaggedKey")
			{
				auto fCheck = [&](NStr::CStr const &_Yaml, NStr::CStr const &_ExpectedValue)
					{
						DMibTestPath(_Yaml);

						auto Expected = CEJsonWithoutMeta::fs_FromStringYaml("b: " + _ExpectedValue + "\n")["b"];
						auto fValue = [](auto const &_Value)
							{
								return _Value.f_IsArray() ? _Value.f_Array()[1] : _Value["b"];
							}
						;

						DMibExpect(fValue(CEJsonWithoutMeta::fs_FromStringYaml(_Yaml)), ==, Expected);

						auto Value = CEJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(fValue(Value), ==, CEJsonWithMeta::fs_FromCompatible(Expected));

						auto Block = Value.f_ToStringYaml();
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Block), ==, Value);
						DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Block).f_ToStringYaml(), ==, Block);

						auto Flow = Value.f_ToStringYamlFlow();
						DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow(Flow), ==, Value);

						auto Json = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						DMibExpect(fValue(Json), ==, CJsonWithMeta::fs_FromStringYaml("b: " + _ExpectedValue + "\n")["b"]);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(Json.f_ToStringYaml()), ==, Json);
					}
				;

				fCheck("&a !t foo: 1\nb: *a\n", "!t foo");
				fCheck("&a !t \"5\": 1\nb: *a\n", "!t \"5\"");
				fCheck("&a !t : 1\nb: *a\n", "!t");
				fCheck("&a !!str 5: 1\nb: *a\n", "\"5\"");
				fCheck("&a ! 5: 1\nb: *a\n", "\"5\"");
				fCheck("? &a !t foo\n: 1\nb: *a\n", "!t foo");
				fCheck("? &a !t 'foo'\n: 1\nb: *a\n", "!t foo");
				fCheck("? &a !t |\n  foo\n: 1\nb: *a\n", "!t \"foo\\n\"");
				fCheck("? &a !t\n: 1\nb: *a\n", "!t");
				fCheck("{&a !t foo: 1, b: *a}\n", "!t foo");
				fCheck("[&a !t foo: 1, *a]\n", "!t foo");
				fCheck("[&a !t \"5\": 1, *a]\n", "!t \"5\"");
				fCheck("[? &a !t foo : 1, *a]\n", "!t foo");

				for (NStr::CStr const &Plain : {"5", "0x1F", "0o17", "1.5", "true", "null", "-.inf"})
				{
					fCheck("&a !t {}: 1\nb: *a\n"_f << Plain, "!t " + Plain);
					fCheck("? &a !t {}\n: 1\nb: *a\n"_f << Plain, "!t " + Plain);
					fCheck("{{&a !t {}: 1, b: *a}\n"_f << Plain, "!t " + Plain);
					fCheck("[&a !t {}: 1, *a]\n"_f << Plain, "!t " + Plain);
					fCheck("[? &a !t {} : 1, *a]\n"_f << Plain, "!t " + Plain);
				}

				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("- &a !t foo: 1\n- *a : 2\n"), ==, CEJsonWithoutMeta::fs_FromString("[{\"foo\": 1}, {\"foo\": 2}]"));
				NStr::CStr Text = "!t &a foo: 1\nb: *a\nc:\n  *a : 2\n";
				DMibExpect(CJsonOrderedYaml::fs_FromStringYaml(Text).f_ToStringYaml(), ==, Text);
				DMibExpect(CEJsonOrderedYaml::fs_FromStringYaml(Text).f_ToStringYaml(), ==, Text);

				auto Changed = CEJsonOrderedYaml::fs_FromStringYaml("&a !t foo: 1\nb: *a\n");
				Changed["b"].f_SetType(EJsonType_String);
				Changed["b"].f_String() = "foo";
				DMibExpect(CEJsonOrderedYaml::fs_FromStringYaml(Changed.f_ToStringYaml()), ==, Changed);
			};

			DMibTestCategory("PayloadTimestamps")
			{
				// A timestamp inside a user type becomes a JSON $date with millisecond precision.
				auto fCheck = [&](NStr::CStr const &_Time, int64 _Milliseconds, NStr::CStr const &_Written)
					{
						DMibTestPath(_Time);
						auto Value = CEJsonWithoutMeta::fs_FromStringYaml("a: !t {{d: !!timestamp {}}\n"_f << _Time);
						DMibExpect(Value["a"].f_UserType().m_Value["d"]["$date"].f_Integer(), ==, _Milliseconds);
						DMibExpect(Value.f_ToStringYaml(), ==, "a: !t {d: !!timestamp " + _Written + "}\n");
						DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
					}
				;

				fCheck("2001-01-01T00:00:00.123Z", 978307200123, "2001-01-01T00:00:00.123Z");
				fCheck("2001-01-01T00:00:00.0001Z", 978307200000, "2001-01-01T00:00:00Z");
				fCheck("2001-01-01T00:00:00.1236Z", 978307200124, "2001-01-01T00:00:00.124Z");
				fCheck("2001-01-01T00:00:00.9996Z", 978307201000, "2001-01-01T00:00:01Z");

				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("a: !!timestamp 2001-01-01T00:00:00.0001Z\n").f_ToStringYaml(), ==, "a: !!timestamp 2001-01-01T00:00:00.0001Z\n");
			};

			DMibTestCategory("Undefined")
			{
				constexpr auto c_Flag = EJsonDialectFlag_AllowUndefined;
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty)
					{
						DMibTestPath(_Type);

						auto Value = tf_CJson::fs_FromString("{\"a\": undefined, \"b\": [undefined, null, \"undefined\", {\"c\": undefined}], \"d\": 1}", {}, c_Flag);
						auto Block = Value.f_ToStringYaml("  ", c_Flag);
						DMibExpect(Block.f_Replace("\"", ""), ==, "a: !undefined\nb:\n  - !undefined\n  - null\n  - undefined\n  -\n    c: !undefined\nd: 1\n");
						DMibExpect(tf_CJson::fs_FromStringYaml(Block, {}, c_Flag), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYaml(Block, {}, c_Flag).f_ToStringYaml("  ", c_Flag), ==, Block);

						auto Flow = Value.f_ToStringYamlFlow(nullptr, c_Flag);
						DMibExpect(Flow.f_Replace("\"", ""), ==, "{a: !undefined, b: [!undefined, null, undefined, {c: !undefined}], d: 1}");
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Flow, {}, c_Flag), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Flow, {}, c_Flag).f_ToStringYamlFlow(nullptr, c_Flag), ==, Flow);

						DMibExpect(_Empty.f_ToStringYaml("  ", c_Flag), ==, "!undefined\n");
						DMibExpect(tf_CJson::fs_FromStringYaml("!undefined\n", {}, c_Flag).f_IsValid(), ==, false);

						auto Error = DMibErrorInstance("Set EJsonDialectFlag_AllowUndefined to write undefined YAML values");
						DMibExpectException(Value.f_ToStringYaml(), Error);
						DMibExpectException(Value.f_ToStringYamlFlow(), Error);
						DMibExpect(tf_CJson::fs_FromStringYaml("a: !undefined\n")["a"].f_IsValid(), ==, true);
					}
				;

				fCheck("Json", CJsonWithoutMeta());
				fCheck("JsonYaml", CJsonWithMeta());
				fCheck("EJson", CEJsonWithoutMeta());
				fCheck("EJsonYaml", CEJsonWithMeta());

				NStr::CStr Text = "a: &x !undefined # c\nb: *x\n# d\nc: 1\n";
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Text, {}, c_Flag).f_ToStringYaml("  ", c_Flag), ==, Text);

				// The empty !undefined node is reserved for undefined values. Null needs explicit text.
				auto fCheckNull = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty)
					{
						DMibTestPath(_Type);
						for (auto Flags : {EJsonDialectFlag_None, c_Flag})
						{
							DMibTestPath("Flags {}"_f << uint32(Flags));
							for (NStr::CStr const &Null : {"!undefined null", "!<!undefined> null", "&x !undefined null", "!undefined ~", "!undefined"})
							{
								if (Null == "!undefined" && Flags == c_Flag)
									continue;

								DMibTestPath(Null);
								auto Value = tf_CJson::fs_FromStringYaml("a: {}\nb: [{}, 1]\n"_f << Null << Null.f_Replace("&x ", ""), {}, Flags);
								for (bool bFlow : {false, true})
								{
									DMibTestPath("Flow {}"_f << bFlow);
									auto Text = bFlow ? Value.f_ToStringYamlFlow(nullptr, c_Flag) : Value.f_ToStringYaml("  ", c_Flag);
									DMibExpect(Text.f_Split("undefined").f_GetLen(), ==, 3)(Text);
									DMibExpect(Text.f_Split(" null").f_GetLen(), ==, 3)(Text);

									auto Reparsed = tf_CJson::fs_FromStringYaml(Text, {}, c_Flag);
									DMibExpect(Reparsed, ==, Value);
									DMibExpect(bFlow ? Reparsed.f_ToStringYamlFlow(nullptr, c_Flag) : Reparsed.f_ToStringYaml("  ", c_Flag), ==, Text);
								}
							}
						}
					}
				;

				fCheckNull("NullJsonYaml", CJsonWithMeta());
				fCheckNull("NullEJsonYaml", CEJsonWithMeta());

				auto fCheckHandle = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty)
					{
						DMibTestPath(_Type);
						NStr::CStr Block = "%TAG ! tag:x,2000:\n---\na: !<!undefined>\nb: !<!undefined> null\nc: !t 1\n";
						auto Value = tf_CJson::fs_FromStringYaml(Block, {}, c_Flag);
						DMibExpect(Value["a"].f_IsValid(), ==, false);
						DMibExpect(Value["b"].f_IsValid(), ==, true);
						DMibExpect(Value.f_ToStringYaml("  ", c_Flag), ==, Block);

						auto Flow = Value.f_ToStringYamlFlow(nullptr, c_Flag);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Flow, {}, c_Flag), ==, Value)(Flow);

						DMibExpect(tf_CJson::fs_FromStringYaml("%TAG ! tag:x,2000:\n---\na: !undefined\n", {}, c_Flag)["a"].f_IsValid(), ==, true);
					}
				;

				fCheckHandle("HandleJsonYaml", CJsonWithMeta());
				fCheckHandle("HandleEJsonYaml", CEJsonWithMeta());

				DMibExpect(CJsonWithMeta::fs_FromStringYaml("a: !t null\n").f_ToStringYaml(), ==, "a: !t\n");

				CEJsonWithoutMeta UserType(EJsonType_Object);
				UserType["a"].f_UserType().m_Type = "undefined";
				UserType["a"].f_UserType().m_Value = nullptr;
				UserType["b"].f_UserType().m_Type = "undefined";
				UserType["b"].f_UserType().m_Value = "";
				DMibExpect(UserType.f_ToStringYaml("  ", c_Flag), ==, "a: !undefined null\nb: !undefined \"\"\n");
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(UserType.f_ToStringYaml("  ", c_Flag), {}, c_Flag), ==, UserType);

				CEJsonWithoutMeta Payload(EJsonType_Object);
				Payload["a"].f_UserType().m_Type = "t";
				Payload["a"].f_UserType().m_Value = CJsonWithoutMeta::fs_FromString("{\"b\": undefined}", {}, c_Flag);
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Payload.f_ToStringYaml("  ", c_Flag), {}, c_Flag), ==, Payload);
				Payload["a"].f_UserType().m_Value = CJsonWithoutMeta();
				DMibExpectException(Payload.f_ToStringYaml("  ", c_Flag), DMibErrorInstance("YAML cannot represent an undefined user type payload"));
			};

			DMibTestCategory("AliasKeySpacing")
			{
				NStr::CStr LongText;
				LongText.f_AddChars('x', 1100);
				auto Text = "- &k " + LongText + "\n-\n  *k : 2\n-\n  *k : # c\n    d: 1\n";
				auto Value = CJsonWithMeta::fs_FromStringYaml(Text);
				DMibExpect(Value.f_ToStringYaml(), ==, Text);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("- &k " + LongText + "\n- *k : 2\n").f_ToStringYamlFlow(), ==, "[&k " + LongText + ", {*k : 2}]");

				auto Explicit = "- &" + LongText + " k\n-\n  ? *" + LongText + "\n  : 2\n";
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Explicit).f_ToStringYaml(), ==, Explicit);
			};

			DMibTestCategory("NestingDepth")
			{
				auto fText = [](NStr::CStr const &_Start, umint _nLevels, NStr::CStr const &_End) -> NStr::CStr
					{
						NStr::CStr Text;
						for (umint iLevel = 0; iLevel < _nLevels; ++iLevel)
							Text += _Start;
						for (umint iLevel = 0; iLevel < _nLevels; ++iLevel)
							Text += _End;

						return Text;
					}
				;

				auto fIsTooDeep = [](NStr::CStr const &_Yaml)
					{
						try
						{
							CEJsonWithMeta::fs_FromStringYaml(_Yaml);
						}
						catch (NStr::CExceptionParse const &_Exception)
						{
							return _Exception.f_GetErrorStr().f_Find("YAML collection nesting limit exceeded") >= 0;
						}

						return false;
					}
				;

				auto fMappings = [](umint _nLevels)
					{
						NStr::CStr Text;
						for (umint iLevel = 0; iLevel < _nLevels; ++iLevel)
						{
							Text.f_AddChars(' ', iLevel);
							Text += "a:\n";
						}

						return Text;
					}
				;

				DMibExpect(fIsTooDeep(fText("[", 128, "]")), ==, false);
				DMibExpect(fIsTooDeep(fText("[", 129, "]")), ==, true);
				DMibExpect(fIsTooDeep(fText("- ", 128, "")), ==, false);
				DMibExpect(fIsTooDeep(fText("- ", 129, "")), ==, true);
				DMibExpect(fIsTooDeep(fMappings(128)), ==, false);
				DMibExpect(fIsTooDeep(fMappings(129)), ==, true);

				for (NStr::CStr const &Start : {"[", "{a: ", "[a: ", "[? ", "- ", "? ", "!t [", "&a ["})
				{
					DMibTestPath(Start);
					DMibExpect(fIsTooDeep(fText(Start, 100000, "")), ==, true);
				}

				// Each [a: ...] adds two levels, one for the sequence and one for the mapping.
				DMibExpect(fIsTooDeep(fText("[a: ", 64, "]")), ==, false);
				DMibExpect(fIsTooDeep(fText("[a: ", 65, "]")), ==, true);

				// Each alias refers to the previous sequence. The brackets around it add one level of nesting.
				auto fChain = [](umint _nLines)
					{
						NStr::CStr Text = "a0: &a0 []\n";
						for (umint iLine = 1; iLine < _nLines; ++iLine)
							Text += "a{}: &a{} [*a{}]\n"_f << iLine << iLine << (iLine - 1);

						return Text;
					}
				;

				DMibExpect(fIsTooDeep(fChain(127)), ==, false);
				DMibExpect(fIsTooDeep(fChain(128)), ==, true);
				DMibExpect(fIsTooDeep(fChain(100000)), ==, true);

				auto Chain = CEJsonWithMeta::fs_FromStringYaml(fChain(127));
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Chain.f_ToStringYaml()), ==, Chain);
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(CEJsonWithoutMeta::fs_FromCompatible(Chain).f_ToStringYaml()), ==, CEJsonWithoutMeta::fs_FromCompatible(Chain));

				// Wrapping a copy of a126 in the sequence under z brings the expanded depth to 129.
				auto DeeperChain = Chain;
				auto LastEntry = Chain["a126"];
				DeeperChain["z"].f_Insert(fg_Move(LastEntry));
				DMibExpectException(DeeperChain.f_ToStringYaml(), DMibErrorInstance("Cannot write YAML beyond the collection nesting limit"));
				DMibExpectException(DeeperChain.f_ToStringYamlFlow(), DMibErrorInstance("Cannot write YAML beyond the collection nesting limit"));

				auto fCheckAliasWritten = [&]<typename tf_CJson>(tf_CJson const &_Empty, ch8 const *_pText, umint _nMaxLevels)
					{
						DMibTestPath("Alias {}"_f << _pText);
						for (umint nLevels : {_nMaxLevels, _nMaxLevels + 1})
						{
							DMibTestPath("{} levels"_f << nLevels);
							auto Value = tf_CJson::fs_FromStringYaml(_pText);
							auto Alias = Value[1];
							for (umint iLevel = 0; iLevel < nLevels; ++iLevel)
							{
								tf_CJson Outer = _Empty;
								Outer.f_Insert(fg_Move(Alias));
								Alias = fg_Move(Outer);
							}
							Value[1] = fg_Move(Alias);

							if (nLevels == _nMaxLevels)
							{
								auto Written = Value.f_ToStringYaml();
								DMibExpect(Written.f_Find("*x"), >=, 0);
								DMibExpect(tf_CJson::fs_FromStringYaml(Written), ==, Value);
								DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
							}
							else
							{
								auto Error = DMibErrorInstance("Cannot write YAML beyond the collection nesting limit");
								DMibExpectException(Value.f_ToStringYaml(), Error);
								DMibExpectException(Value.f_ToStringYamlFlow(), Error);
							}
						}
					}
				;

				fCheckAliasWritten(CJsonWithMeta(), "- &x [[1]]\n- *x\n", 125);
				fCheckAliasWritten(CJsonWithMeta(), "- &x {a: [], b: 1}\n- *x\n", 125);
				fCheckAliasWritten(CJsonWithMeta(), "- &x []\n- *x\n", 126);
				fCheckAliasWritten(CJsonWithMeta(), "- &x 1\n- *x\n", 127);
				fCheckAliasWritten(CEJsonWithMeta(), "- &x !t [[1]]\n- *x\n", 125);
				fCheckAliasWritten(CEJsonWithMeta(), "- [&y [1], &x [*y]]\n- *x\n", 125);

				auto fNested = [&](umint _nEntries, umint _nLevels)
					{
						NStr::CStr Text = "- &a0 x\n";
						for (umint iEntry = 1; iEntry <= _nEntries; ++iEntry)
							Text += "- &a{} {}*a{}{}\n"_f << iEntry << fText("[", _nLevels, "") << (iEntry - 1) << fText("]", _nLevels, "");

						return Text;
					}
				;

				DMibExpect(fIsTooDeep(fNested(1, 127)), ==, false);
				DMibExpect(fIsTooDeep(fNested(2, 63)), ==, false);
				DMibExpect(fIsTooDeep(fNested(2, 64)), ==, true);
				DMibExpect(fIsTooDeep(fNested(100, 120)), ==, true);

				DMibExpect(fIsTooDeep("- &a {{b: !t {}}\n- {}*a{}\n"_f << fText("[", 60, "]") << fText("[", 66, "") << fText("]", 66, "")), ==, false);
				DMibExpect(fIsTooDeep("- &a {{b: !t {}}\n- {}*a{}\n"_f << fText("[", 60, "]") << fText("[", 67, "") << fText("]", 67, "")), ==, true);
				DMibExpect(fIsTooDeep("- [&a [], {}]\n- {}*a{}\n"_f << fText("[", 100, "]") << fText("[", 126, "") << fText("]", 126, "")), ==, false);
				DMibExpect(fIsTooDeep("- &b [{}, &a []]\n- {}*a{}\n"_f << fText("[", 100, "]") << fText("[", 126, "") << fText("]", 126, "")), ==, false);
				DMibExpect(fIsTooDeep("- &b [{}, &a []]\n- {}*b{}\n"_f << fText("[", 100, "]") << fText("[", 26, "") << fText("]", 26, "")), ==, false);
				DMibExpect(fIsTooDeep("- &b [{}, &a []]\n- {}*b{}\n"_f << fText("[", 100, "]") << fText("[", 27, "") << fText("]", 27, "")), ==, true);

				auto fCheckWritten = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty)
					{
						DMibTestPath(_Type);
						for (umint nLevels : {umint(128), umint(129)})
						{
							for (umint iKind = 0; iKind < 3; ++iKind)
							{
								DMibTestPath("{} levels of kind {}"_f << nLevels << iKind);
								tf_CJson Value = _Empty;
								Value = EJsonType_Array;
								for (umint iLevel = 1; iLevel < nLevels; ++iLevel)
								{
									tf_CJson Outer;
									if (iKind == 1 || (iKind == 2 && iLevel % 2))
										Outer["a"] = fg_Move(Value);
									else
										Outer.f_Insert(fg_Move(Value));
									Value = fg_Move(Outer);
								}

								if (nLevels == 128)
								{
									DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
									DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
								}
								else
								{
									auto Error = DMibErrorInstance("Cannot write YAML beyond the collection nesting limit");
									DMibExpectException(Value.f_ToStringYaml(), Error);
									DMibExpectException(Value.f_ToStringYamlFlow(), Error);
								}
							}
						}
					}
				;

				fCheckWritten("Json", CJsonWithoutMeta());
				fCheckWritten("JsonYaml", CJsonWithMeta());
				fCheckWritten("EJson", CEJsonWithoutMeta());
				fCheckWritten("EJsonYaml", CEJsonWithMeta());

				for (umint nLevels : {umint(127), umint(128)})
				{
					DMibTestPath("User type {}"_f << nLevels);
					CEJsonWithoutMeta UserType;
					UserType["a"].f_UserType().m_Type = "t";
					UserType["a"].f_UserType().m_Value = CJsonWithoutMeta::fs_FromString(fText("[", nLevels, "]"));
					if (nLevels == 127)
						DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(UserType.f_ToStringYaml()), ==, UserType);
					else
						DMibExpectExceptionType(UserType.f_ToStringYaml(), NException::CException);
				}

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(fText("- [[]]\n", 200, "")).f_ToStringYaml().f_IsEmpty(), ==, false);
				DMibExpect(fIsTooDeep(fText("- [[]]\n", 200, "")), ==, false);
			};

			DMibTestCategory("TagPrefixFirstCharacter")
			{
				for (NStr::CStr const &Prefix : {",x", "[x", "]x", ","})
				{
					DMibTestPath(Prefix);
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e! {}\n---\na\n"_f << Prefix), fs_MakeParseException("Invalid YAML %TAG directive", 1, 1, 0));
				}

				for (NStr::CStr const &Prefix : {"!", "!,x", "x,[]", "%2Cx", "tag:x,2000:"})
				{
					DMibTestPath(Prefix);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e! {}\n---\na\n"_f << Prefix).f_String(), ==, "a");
				}
			};

			DMibTestCategory("FlowCommentAfterProperties")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty, NStr::CStr const &_Yaml, NContainer::TCVector<NStr::CStr> const &_Comments)
					{
						DMibTestPath("{} {}"_f << _Type << _Yaml);
						auto Value = tf_CJson::fs_FromStringYaml(_Yaml);
						for (bool bFlow : {false, true})
						{
							DMibTestPath(NStr::CStr(bFlow ? "Flow" : "Block"));
							auto Written = bFlow ? Value.f_ToStringYamlFlow() : Value.f_ToStringYaml();
							for (auto const &Comment : _Comments)
							{
								DMibTestPath(Comment);
								DMibExpect(Written.f_Find(Comment), >=, 0)(Written);
								DMibExpect(Written.f_Find(Comment), ==, Written.f_FindReverse(Comment))(Written);
							}

							auto Reparsed = bFlow ? tf_CJson::fs_FromStringYamlFlow(Written) : tf_CJson::fs_FromStringYaml(Written);
							DMibExpect(Reparsed, ==, Value);
							DMibExpect(bFlow ? Reparsed.f_ToStringYamlFlow() : Reparsed.f_ToStringYaml(), ==, Written);
						}
					}
				;
				auto fCheckBoth = [&](NStr::CStr const &_Yaml, NContainer::TCVector<NStr::CStr> const &_Comments)
					{
						fCheck("Json", CJsonWithMeta(), _Yaml, _Comments);
						fCheck("EJson", CEJsonWithMeta(), _Yaml, _Comments);
					}
				;

				DMibExpect(CJsonWithMeta::fs_FromStringYaml("[!t # c1\n x # c2\n]")[0].f_Yaml().f_LineComment(), ==, " # c1 # c2");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("- !t # c1\n  x # c2\n")[0].f_Yaml().f_LineComment(), ==, " # c1 # c2");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml("{a: &x # c1\n  b # c2\n}")["a"].f_Yaml().f_LineComment(), ==, " # c1 # c2");
				fCheckBoth("[!t # c1\n x # c2\n]", {"# c1", "# c2"});
				fCheckBoth("[!t # c1\n x, # c2\n y]", {"# c1", "# c2"});
				fCheckBoth("[!t # c1\n &x # c2\n [1] # c3\n # c4\n, *x]", {"# c1", "# c2", "# c3", "# c4"});
				fCheckBoth("{a: &x # c1\n  b # c2\n}", {"# c1", "# c2"});
				fCheckBoth("{a: !t # c1\n  b # c2\n, c: d}", {"# c1", "# c2"});

				fCheckBoth("[? !t # c\n a : b]", {"# c"});
				fCheckBoth("[? &k # c\n a : b, *k ]", {"# c"});
				fCheckBoth("[? !t # c1\n a # c2\n : b # c3\n]", {"# c1", "# c2", "# c3"});
				fCheckBoth("{? !t # c\n a : b}", {"# c"});
				fCheckBoth("? !t # c\n  a\n: b\n", {"# c"});
			};

			DMibTestCategory("ByteOrderMarkAfterDocumentEnd")
			{
				for (NStr::CStr const &After : {"", "\n", "# c\n", "# c", "\n# c\n", "# c\n\xef\xbb\xbf# d\n", "...\n", "...\n\xef\xbb\xbf"})
				{
					DMibTestPath("After {}"_f << After);
					NStr::CStr Text = "a\n...\n\xef\xbb\xbf" + After;
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Text).f_String(), ==, "a");

					auto Value = CJsonWithMeta::fs_FromStringYaml(Text);
					DMibExpect(Value.f_String(), ==, "a");
					DMibExpect(Value.f_ToStringYaml().f_FindChar('#') >= 0, ==, After.f_FindChar('#') >= 0);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()).f_ToStringYaml(), ==, Value.f_ToStringYaml());
				}

				auto pMultipleError = "Expected end of input after one YAML document";
				auto pCharacterError = "This character requires a quoted YAML scalar";
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n\xef\xbb\xbf---\n"), fs_MakeParseException(pMultipleError, 3, 1, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n\xef\xbb\xbf%YAML 1.2\n"), fs_MakeParseException(pMultipleError, 3, 1, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n\xef\xbb\xbf" "b\n"), fs_MakeParseException("Unexpected character after YAML document", 3, 1, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n \xef\xbb\xbf"), fs_MakeParseException(pCharacterError, 3, 2, 7));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n# \x7f\n\xef\xbb\xbf"), fs_MakeParseException(pCharacterError, 3, 3, 8));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n...\n\xef\xbb\xbf# \x7f\n"), fs_MakeParseException(pCharacterError, 3, 3, 8));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a\n\xef\xbb\xbf"), fs_MakeParseException(pCharacterError, 2, 1, 2));
			};

			DMibTestCategory("ByteOrderMarkBeforeDocument")
			{
				NStr::CStr const Mark = "\xef\xbb\xbf";
				auto Expected = CJsonWithoutMeta::fs_FromString("{\"a\": {\"b\": 1}, \"c\": [2]}");
				NStr::CStr const Document = "a:\n  b: 1\nc:\n- 2\n";
				NStr::CStr const Prefixes[] =
					{
						"# c\n" + Mark
						, "\n" + Mark
						, "# c\n" + Mark + "# d\n"
						, "# c\n" + Mark + "# d\n" + Mark
						, Mark + "# c\n" + Mark
						, "# c\r\n" + Mark + "---\n"
						, "# c\n" + Mark + "%YAML 1.2\n---\n"
						, "# c\n" + Mark + "%TAG !e! tag:x:\n# d\n---\n"
					}
				;
				for (auto const &Prefix : Prefixes)
				{
					DMibTestPath("Prefix {}"_f << (&Prefix - Prefixes));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Prefix + Document), ==, Expected);

					auto Value = CJsonWithMeta::fs_FromStringYaml(Prefix + Document);
					auto Written = Value.f_ToStringYaml();
					DMibExpect(Value, ==, CJsonWithMeta::fs_FromStringYaml(Document));
					DMibExpect(Written.f_Find("# c") >= 0, ==, Prefix.f_Find("# c") >= 0);
					DMibExpect(Written.f_Find("# d") >= 0, ==, Prefix.f_Find("# d") >= 0);
					DMibExpect(Written.f_Find(Mark), <, 0);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Written).f_ToStringYaml(), ==, Written);
				}

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark + "a\n").f_String(), ==, "a");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark + "|\n  a\n").f_String(), ==, "a\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("# c\n" + Mark + "[1]").f_ToStringYamlFlow(), ==, "[1]");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark).f_IsNull(), ==, true);

				// Byte order marks in the document prefix do not advance error locations.
				auto fError = [](NStr::CStr const &_Text) -> NStr::CStr
					{
						try
						{
							CJsonWithoutMeta::fs_FromStringYaml(_Text);
						}
						catch (NStr::CExceptionParse const &_Exception)
						{
							auto const &Error = _Exception.f_GetSpecific()[0];

							return "{}:{}:{} {}"_f << Error.m_Location.m_Line << Error.m_Location.m_Column << Error.m_Location.m_Character << Error.m_Error;
						}

						return {};
					}
				;
				DMibExpect(fError("# c\n" + Mark + "foo: *a\n").f_StartsWith("2:"), ==, true);
				for (NStr::CStr const &Text : {"foo: [1", "foo: *a\n", "\x01", "foo: \x01", "foo: 1\nfoo: 2\n"})
				{
					DMibTestPath("Location {}"_f << Text.f_Replace("\x01", "Control"));
					auto Unmarked = fError("# c\n" + Text);
					DMibExpect(Unmarked, !=, "");
					DMibExpect(fError("# c\n" + Mark + Text), ==, Unmarked);
					DMibExpect(fError(Mark + "# c\n" + Mark + Text), ==, Unmarked);
					DMibExpect(fError(Mark + Text), ==, fError(Text));
				}
				auto pDuplicateError = "Duplicate YAML mapping key";
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark + "a: 1\na: 2\n"), fs_MakeParseException(pDuplicateError, 3, 1, 9));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark + "{a: 1, a: 2}\n"), fs_MakeParseException(pDuplicateError, 2, 8, 11));

				auto pCharacterError = "This character requires a quoted YAML scalar";
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# c\n " + Mark + "a: 1\n"), fs_MakeParseException(pCharacterError, 2, 2, 5));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# c" + Mark + "\na: 1\n"), fs_MakeParseException(pCharacterError, 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# \x7f\n" + Mark + "a: 1\n"), fs_MakeParseException(pCharacterError, 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("# c\n" + Mark + "a: 1\n" + Mark + "b: 2\n"), fs_MakeParseException(pCharacterError, 3, 1, 9));
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("--- # c\n" + Mark + "a: 1\n"), NStr::CExceptionParse);
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.2\n" + Mark + "---\na: 1\n"), NStr::CExceptionParse);
			};

			DMibTestCategory("BlockSeparator")
			{
				auto Value = CEJsonWithMeta::fs_FromStringYaml
					(
						"# l\na: # c\n  - b: 1 # d\n    # e\n    f: |2\n       g\n      h\n  - [1, # i\n     2]\n  - !t\n    j: k\nl: &m\n  n: >-\n    o\n    p\nq: *m\n"
					)
				;
				for (umint nSpaces : {umint(1), umint(2), umint(3), umint(8), umint(9), umint(10), umint(20)})
				{
					DMibTestPath("Spaces {}"_f << nSpaces);
					NStr::CStr Separator;
					Separator.f_AddChars(' ', nSpaces);
					auto Written = Value.f_ToStringYaml(Separator);
					DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Written), ==, Value);
					DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Written).f_ToStringYaml(Separator), ==, Written);

					auto Plain = CEJsonWithoutMeta::fs_FromCompatible(Value);
					DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Plain.f_ToStringYaml(Separator)), ==, Plain);
				}

				auto SeparatorError = DMibErrorInstance("Use one or more spaces for YAML block indentation");
				for (ch8 const *pSeparator : {"", "\t", " \t", "\t ", "  a", "\n"})
				{
					DMibTestPath("Refused {}"_f << NStr::CStr(pSeparator).f_Replace("\t", "Tab").f_Replace("\n", "LineFeed"));
					DMibExpectException(Value.f_ToStringYaml(pSeparator), SeparatorError);
					DMibExpectException(CJsonWithoutMeta(1).f_ToStringYaml(pSeparator), SeparatorError);
					DMibExpectException(Value.f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag_None, pSeparator), SeparatorError);
				}

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n").f_ToStringYamlFlow("\t"), ==, "{a: 1}");
			};

			DMibTestCategory("CoreTagOfOtherValue")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty, NStr::CStr const &_Json, NStr::CStr const &_Tag, bool _bWritten)
					{
						DMibTestPath("{} {} {}"_f << _Type << _Tag << _Json);
						tf_CJson Value = _Empty;
						Value["a"] = tf_CJson::fs_FromString(_Json);
						Value["a"].f_Yaml().f_SetTag("!!", fg_TempCopy(_Tag), "tag:yaml.org,2002:" + _Tag);
						DMibExpect(Value.f_ToStringYaml().f_Find("!!") >= 0, ==, _bWritten);
						DMibExpect(Value.f_ToStringYamlFlow().f_Find("!!") >= 0, ==, _bWritten);
						DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				for (NStr::CStr const &Tag : {"binary", "timestamp"})
				{
					for (NStr::CStr const &Json : {"5", "1.5", "true", "null", "{}", "{\"b\": 1}", "[]", "[1]", "\"c\"", "\"\"", "\"5\""})
					{
						fCheck("Json", CJsonWithMeta(), Json, Tag, Json.f_StartsWith("\""));
						fCheck("EJson", CEJsonWithMeta(), Json, Tag, false);
					}
				}
			};

			DMibTestCategory("DocumentEndBeforeDocument")
			{
				NStr::CStr const Mark = "\xef\xbb\xbf";
				auto Expected = CJsonWithoutMeta::fs_FromString("{\"a\": [1]}");
				NStr::CStr const Prefixes[] =
					{
						"...\n"
						, "...\n--- "
						, "...\n---\n"
						, "...\n%YAML 1.2\n---\n"
						, "...\n...\n"
						, "# c\n... # d\n# e\n---\n"
						, Mark + "...\n" + Mark
						, "...\n# c\n" + Mark + "...\r\n# d\n" + Mark + "%TAG !e! tag:x:\n---\n"
					}
				;
				for (auto const &Prefix : Prefixes)
				{
					DMibTestPath("Prefix {}"_f << (&Prefix - Prefixes));
					bool bInline = Prefix.f_EndsWith("--- ");
					NStr::CStr Text = Prefix + (bInline ? "{a: [1]}\n" : "a:\n  - 1\n") + "...\n";
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Text), ==, Expected);

					auto Value = CJsonWithMeta::fs_FromStringYaml(Text);
					auto Written = Value.f_ToStringYaml();
					for (ch8 const *pComment : {"# c", "# d", "# e"})
					{
						DMibTestPath(NStr::CStr(pComment));
						DMibExpect(Written.f_Find(pComment) >= 0, ==, Prefix.f_Find(pComment) >= 0);
					}
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Written), ==, Value);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Written).f_ToStringYaml(), ==, Written);
				}

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("...\nfoo").f_String(), ==, "foo");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("...\n--- a").f_String(), ==, "a");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("...\n[1]").f_ToStringYamlFlow(), ==, "[1]");
				for (NStr::CStr const &Empty : {"...", "...\n", "...\n...\n", "# c\n... # d\n", "...\n---\n", "...\n---\n...\n"})
				{
					DMibTestPath("Empty {}"_f << Empty);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Empty).f_IsNull(), ==, true);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Empty).f_ToStringYaml().f_Find("# d") >= 0, ==, Empty.f_Find("# d") >= 0);
				}

				auto pMultipleError = "Expected end of input after one YAML document";
				auto pContentError = "Unexpected character after YAML document";
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("...\na\n...\nb\n"), fs_MakeParseException(pContentError, 4, 1, 10));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("...\na\n---\nb\n"), fs_MakeParseException(pMultipleError, 3, 1, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n...\nb\n"), fs_MakeParseException(pContentError, 3, 1, 8));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n...\n...\n--- b\n"), fs_MakeParseException(pMultipleError, 4, 1, 12));
				DMibExpectExceptionType(CJsonWithoutMeta::fs_FromStringYaml("... a\n"), NStr::CExceptionParse);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(" ...\n").f_String(), ==, "...");
			};

			DMibTestCategory("CommentsFromCode")
			{
				ch8 const * const Texts[] = {"note", " note", "\tnote", "# x\ny: 2", "note\n", "x\r\ny\rz\n", "- a\n\n  b\n", "#", "# c", "\x01", "\nnote"};
				for (auto &pText : Texts)
				{
					for (umint iKind = 0; iKind < 7; ++iKind)
					{
						DMibTestPath("Text {} of kind {}"_f << (&pText - Texts) << iKind);
						auto Value = CJsonWithMeta::fs_FromStringYaml("a: 1\nb:\n  - c\n  - |\n    d\ne: f\n");
						auto Expected = Value;
						auto iMember = Value.f_Object().f_OrderedIterator();
						switch (iKind)
						{
						case 0: Value["a"].f_Yaml().f_SetLineComment(pText); break;
						case 1: Value["b"].f_Yaml().f_SetLeadingComment(pText); break;
						case 2: Value["b"][1].f_Yaml().f_SetLineComment(pText); break;
						case 3: Value["b"][1].f_Yaml().f_SetTrailingComment(pText); break;
						case 4: iMember->f_KeyYaml().f_SetLineComment(pText); break;
						case 5: iMember->f_KeyYaml().f_SetLeadingComment(pText); break;
						default:
							{
								Value.f_Yaml().f_SetLineComment(pText);
								Value.f_Yaml().f_SetTrailingComment(pText);
							}
							break;
						}

						auto Written = Value.f_ToStringYaml();
						DMibExpect(Written.f_FindChar('#'), >=, 0);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(Written), ==, Expected)(Written);
						auto WrittenFlow = Value.f_ToStringYamlFlow();
						DMibExpect(WrittenFlow.f_FindChar('#'), >=, 0);
						DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(WrittenFlow), ==, Expected)(WrittenFlow);
					}
				}

				auto Single = CJsonWithMeta::fs_FromStringYaml("a: 1\n");
				Single["a"].f_Yaml().f_SetLineComment("note");
				DMibExpect(Single.f_ToStringYaml(), ==, "a: 1 # note\n");
				Single["a"].f_Yaml().f_SetLineComment("# x\ny: 2");
				DMibExpect(Single.f_ToStringYaml(), ==, "a: 1 # x y: 2\n");
				Single["a"].f_Yaml().f_SetLineComment("");
				Single["a"].f_Yaml().f_SetLeadingComment("note\n  other\n\n#x\n");
				DMibExpect(Single.f_ToStringYaml(), ==, "# note\n  # other\n\n#x\na: 1\n");

				Single["a"].f_Yaml().f_SetLeadingComment("");
				for (ch8 const *pBlank : {" ", "\t", "\n", " \r\n "})
				{
					DMibTestPath("Blank {} {}"_f << uint32(pBlank[0]) << uint32(pBlank[1]));
					Single["a"].f_Yaml().f_SetLineComment(pBlank);
					DMibExpect(Single.f_ToStringYaml(), ==, "a: 1\n");
				}

				NStr::CStr const WithNull("# x\0y\n# z\n", 10);
				NStr::CStr const Replaced = "# x\xef\xbf\xbdy";
				Single["a"].f_Yaml().f_SetLineComment(fg_TempCopy(WithNull));
				DMibExpect(Single.f_ToStringYaml(), ==, "a: 1 " + Replaced + " # z\n");
				Single["a"].f_Yaml().f_SetLineComment("");
				Single["a"].f_Yaml().f_SetLeadingComment(fg_TempCopy(WithNull));
				DMibExpect(Single.f_ToStringYaml(), ==, Replaced + "\n# z\na: 1\n");
				DMibExpect(Single.f_ToStringYamlFlow().f_Find(Replaced + "\n# z\n"), >=, 0);
				Single["a"].f_Yaml().f_SetLeadingComment("");
				Single["a"] = "b\nc\n";
				Single["a"].f_Yaml().f_SetTrailingComment(fg_TempCopy(WithNull));
				DMibExpect(Single.f_ToStringYaml(), ==, "a: |\n  b\n  c\n" + Replaced + "\n# z\n");

				NStr::CStr Parsed = "#a\n  ## b\n#\nc: 1 #d # e\n#\tf\n\n# j\ng: # h\n  - 2 #\n  #i\n";
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Parsed).f_ToStringYaml(), ==, Parsed);
			};

			DMibTestCategory("CollectionCommentAfterKeyComment")
			{
				// Without properties, the collection needs a separate line to keep its comment distinct from the key comment.
				auto fCheck = [&](NStr::CStr const &_Case, CJsonWithMeta const &_Value, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);
						DMibExpect(_Value.f_ToStringYaml(), ==, _Expected);
						auto Reparsed = CJsonWithMeta::fs_FromStringYaml(_Expected);
						DMibExpect(Reparsed, ==, _Value);
						DMibExpect(Reparsed.f_Object().f_OrderedIterator()->f_KeyYaml().f_LineComment(), ==, " # kc");
						DMibExpect(Reparsed.f_ToStringYaml(), ==, _Expected);
					}
				;

				auto Mapping = CJsonWithMeta::fs_FromStringYaml("key: # kc\n  !t # vc\n  a: 1\n");
				Mapping["key"].f_Yaml().f_SetTag("", "", "");
				fCheck("Mapping", Mapping, "key: # kc\n  # vc\n  a: 1\n");

				auto Sequence = CJsonWithMeta::fs_FromStringYaml("key: # kc\n  &x # vc\n  - 1\nz: 2\n");
				Sequence["key"].f_Yaml().f_SetAnchor("");
				fCheck("Sequence", Sequence, "key: # kc\n  # vc\n  - 1\nz: 2\n");

				auto Flow = CJsonWithMeta::fs_FromStringYaml("key: # kc\n  {a: 1} # vc\n");
				Flow["key"].f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Block);
				fCheck("Flow", Flow, "key: # kc\n  # vc\n  a: 1\n");

				fCheck("Tag", CJsonWithMeta::fs_FromStringYaml("key: # kc\n  !t # vc\n  a: 1\n"), "key: # kc\n  !t # vc\n    a: 1\n");
			};

			DMibTestCategory("NullCharacters")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Value)
					{
						DMibTestPath(_Case);
						auto Error = DMibErrorInstance("Null characters not supported in this implementation");
						DMibExpectException(_Value.f_ToStringYaml(), Error);
						DMibExpectException(_Value.f_ToStringYamlFlow(), Error);
					}
				;

				auto fCheckTypes = [&]<typename tf_CJson>(NStr::CStr const &_Type, tf_CJson const &_Empty)
					{
						DMibTestPath(_Type);
						umint iText = 0;
						for (NStr::CStr const &Text : {NStr::CStr("x\0y", 3), NStr::CStr("x\0", 2), NStr::CStr("x\0y\nz", 5), NStr::CStr("5\0", 2)})
						{
							DMibTestPath("Text {}"_f << iText++);
							tf_CJson Value = _Empty;
							Value["k"] = Text;
							fCheck("Value", Value);

							tf_CJson Key = _Empty;
							Key[Text] = 1;
							fCheck("Key", Key);
						}
					}
				;

				fCheckTypes("Json", CJsonWithoutMeta());
				fCheckTypes("JsonYaml", CJsonWithMeta());
				fCheckTypes("EJson", CEJsonWithoutMeta());
				fCheckTypes("EJsonYaml", CEJsonWithMeta());

				for (NStr::CStr const &Name : {NStr::CStr("a\0b", 3), NStr::CStr("x:\0", 3)})
				{
					DMibTestPath("Name {}"_f << Name[0]);
					CEJsonWithoutMeta UserType;
					UserType["k"].f_UserType().m_Type = Name;
					UserType["k"].f_UserType().m_Value = 1;
					fCheck("UserType", UserType);

					CJsonWithMeta Prefix;
					Prefix["k"] = 1;
					Prefix.f_Yaml().f_DocumentTagHandles()["!e!"] = Name;
					fCheck("Prefix", Prefix);
				}
			};

			DMibTestCategory("UserTypeTagForm")
			{
				for
				(
					NStr::CStr const &Text :
					{
						"%TAG !e! !my-\n---\na: !e!x 5\n"
						, "%TAG !e! tag:x:\n---\na: !e!x 5\n"
						, "%TAG !e! !my-\n---\na: !e!x\n  - 5\n"
						, "a: !<!t> 5\n"
						, "a: !<!t>\n  b: 1\n"
						, "a: !t '5'\n"
						, "a: !t \"b\"\n"
						, "a: !<x:y> '5'\n"
						, "a: !t &x 5\nb: *x\n"
						, "a: !<!t> &x\n  b: 1\nc: *x\n"
						, "a: !t\n"
						, "a: !<!t>\n"
						, "a: !undefined null\n"
						, "a: !t {b: 1}\n"
						, "a: !<!t> [1]\n"
					}
				)
				{
					DMibTestPath(Text);
					auto Value = CEJsonWithMeta::fs_FromStringYaml(Text);
					DMibExpect(Value.f_ToStringYaml(), ==, Text);
					DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
				}

				auto Changed = CEJsonWithMeta::fs_FromStringYaml("%TAG !e! !my-\n---\na: !e!x 5\n");
				Changed["a"].f_UserType().m_Type = "t";
				DMibExpect(Changed.f_ToStringYaml(), ==, "%TAG !e! !my-\n---\na: !t 5\n");
				Changed["a"].f_UserType().m_Type = "!my-x";
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Changed.f_ToStringYaml()), ==, Changed);
			};

			DMibTestCategory("QuotedStyleOfTaggedNumber")
			{
				auto fCheck = [&](NStr::CStr const &_Name, CJsonWithMeta const &_Value, NStr::CStr const &_Written, NStr::CStr const &_CoreTag)
					{
						DMibTestPath(_Name);
						for (auto Style : {EYamlScalarStyle_SingleQuoted, EYamlScalarStyle_DoubleQuoted, EYamlScalarStyle_Literal, EYamlScalarStyle_Folded})
						{
							DMibTestPath("Style {}"_f << uint32(Style));
							CJsonWithMeta Value;
							Value["a"] = _Value;
							Value["a"].f_Yaml().f_SetTag("!", "t", "!t");
							Value["a"].f_Yaml().f_SetScalarStyle(Style);
							DMibExpect(Value.f_ToStringYaml(), ==, "a: !t " + _Written + "\n");
							DMibExpect(Value.f_ToStringYamlFlow(), ==, "{a: !t " + _Written + "}");
							DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);

							{
								DMibTestPath("Core tag");
								Value["a"].f_Yaml().f_SetTag("!!", fg_TempCopy(_CoreTag), "tag:yaml.org,2002:" + _CoreTag);
								DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
								DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
							}
						}
					}
				;

				fCheck("Integer", 5, "5", "int");
				fCheck("Float", 1.5, "1.5", "float");
				fCheck("Boolean", true, "true", "bool");

				DMibExpect(CJsonWithMeta::fs_FromStringYaml("a: !!int '5'\nb: !t '5'\n").f_ToStringYaml(), ==, "a: !!int '5'\nb: !t '5'\n");

				CJsonWithMeta Undefined;
				Undefined["a"] = nullptr;
				Undefined["a"].f_Yaml().f_SetTag("!", "undefined", "!undefined");
				Undefined["a"].f_Yaml().f_SetScalarStyle(EYamlScalarStyle_SingleQuoted);
				DMibExpect(Undefined.f_ToStringYaml(), ==, "a: !undefined null\n");
			};

			DMibTestCategory("StringMetadataOnlyWhenNeeded")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("a: 1\nb: [2]\nc: 3 # d\n");
				DMibExpect(Value["a"].f_Yaml().f_LeadingComment(), ==, "");
				DMibExpect(Value["a"].f_Yaml().f_TagResolved(), ==, "");
				DMibExpect(Value["a"].f_Yaml().f_Alias(), ==, "");
				DMibExpectFalse(Value["a"].f_Yaml().f_MetadataSlots().m_pStringMetadata);
				DMibExpectFalse(Value["b"].f_Yaml().f_MetadataSlots().m_pStringMetadata);
				DMibExpectFalse(Value["b"][0].f_Yaml().f_MetadataSlots().m_pStringMetadata);
				DMibExpectTrue(Value["c"].f_Yaml().f_MetadataSlots().m_pStringMetadata);

				for (auto &Member : Value.f_Object().f_OrderedIterator())
				{
					DMibTestPath(Member.f_Name());
					DMibExpect(Member.f_KeyYaml().f_LineComment(), ==, "");
					DMibExpectFalse(Member.f_KeyYaml().f_MetadataSlots().m_pStringMetadata);
				}
			};

			DMibTestCategory("BlockCollectionWithTagAndAnchor")
			{
				for
				(
					NStr::CStr const &Text :
					{
						"key: !!map &a\n  b: 1\n"
						, "key: !!map &a # c\n  # d\n  b: 1 # e\n  # f\nother: *a\n"
						, "key: !!seq &a\n  # d\n  - 1 # e\n  - 2\n"
						, "key: &a\n  b: 1\n"
						, "key: !!map &a {b: 1}\n"
						, "- !!seq &a\n  - x\n"
						, "- !!seq &a # c\n  # d\n  - x # e\n  # f\n- *a\n"
						, "- !!map &a\n  # d\n  b: 1 # e\n"
						, "- ! &a\n  - x\n"
						, "- !t &a\n  b:\n    - x\n"
						, "- !!seq &a [x]\n"
					}
				)
				{
					DMibTestPath(Text);
					auto Value = CJsonWithMeta::fs_FromStringYaml(Text);
					DMibExpect(Value.f_ToStringYaml(), ==, Text);
					DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
				}

				CJsonWithMeta Built;
				Built["a"]["b"] = 1;
				Built["a"].f_Yaml().f_SetAnchor("x");
				DMibExpect(Built.f_ToStringYaml(), ==, "a: &x\n  b: 1\n");
			};

			DMibTestCategory("InvalidBlockScalarIndicators")
			{
				for (NStr::CStr const &Text : {"", "a\n", "a", "a\nb", "a\nb\n", "a\n\n"})
				{
					DMibTestPath("Chomp {}"_f << Text);
					auto Value = CJsonWithMeta::fs_FromStringYaml("a: |\n  x\n");
					Value["a"].f_String() = Text;
					auto Expected = Value.f_ToStringYaml();
					Value["a"].f_Yaml().f_SetChompIndicator('x');
					DMibExpect(Value.f_ToStringYaml(), ==, Expected);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml())["a"].f_String(), ==, Text);
				}

				for (smint Hint : {smint(0), smint(10), smint(12), smint(-5)})
				{
					for (NStr::CStr const &Text : {"a\nb\n", " a\nb\n"})
					{
						DMibTestPath("Hint {} {}"_f << Hint << Text);
						auto Value = CJsonWithMeta::fs_FromStringYaml("a:\n  b: |\n    x\n");
						Value["a"]["b"].f_String() = Text;
						auto Expected = Value.f_ToStringYaml();
						Value["a"]["b"].f_Yaml().f_SetBlockIndentHint(Hint);
						DMibExpect(Value.f_ToStringYaml(), ==, Expected);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml())["a"]["b"].f_String(), ==, Text);
					}
				}
			};

			DMibTestCategory("UndefinedInPayloadUserType")
			{
				// Recognizing the nested object as a user type would require both a user type tag and !undefined on one node.
				constexpr EJsonDialectFlag c_Flags = EJsonDialectFlag_AllowUndefined;
				auto fCheck = [&]<typename tf_CJson>(tf_CJson const &_Empty, NStr::CStr const &_Text)
					{
						DMibTestPath("{} {}"_f << tf_CJson::mc_bPreserveYamlMetadata << _Text);
						auto Value = tf_CJson::fs_FromStringYaml(_Text, {}, c_Flags);
						DMibExpect(Value.f_IsUserType(), ==, true);
						DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml("  ", c_Flags), {}, c_Flags), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow(nullptr, c_Flags), {}, c_Flags), ==, Value);
						DMibExpect(tf_CJson::fs_FromString(Value.f_ToString(nullptr, c_Flags), {}, c_Flags), ==, Value);
					}
				;

				for
				(
					NStr::CStr const &Text :
					{
						"!outer [{$type: t, $value: !undefined }]\n"
						, "!outer {x: {$type: t, $value: !undefined }}\n"
						, "!outer\n- $type: t\n  $value: !undefined\n"
						, "!outer {x: {$type: t, $value: {$type: u, $value: !undefined }}}\n"
					}
				)
				{
					fCheck(CEJsonWithoutMeta(), Text);
					fCheck(CEJsonWithMeta(), Text);
				}

				CEJsonWithoutMeta Built;
				Built.f_UserType().m_Type = "outer";
				auto &Payload = Built.f_UserType().m_Value.f_Insert();
				Payload["$type"] = "t";
				Payload["$value"];
				DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Built.f_ToStringYaml("  ", c_Flags), {}, c_Flags), ==, Built);
			};

			DMibTestCategory("TagPrefixEscapedFirstCharacter")
			{
				// Commas and square brackets need percent escapes only at the start of a tag prefix.
				for (NStr::CStr const &Prefix : {"%2Cx", "%5Bx", "%5Dx", "%2C[]", "!,x", "x,[]"})
				{
					DMibTestPath(Prefix);
					NStr::CStr Text = "%TAG !e! {}\n---\n!e!t a\n"_f << Prefix;
					auto Value = CJsonOrderedYaml::fs_FromStringYaml(Text);
					auto Written = Value.f_ToStringYaml();
					DMibExpect(Written.f_LowerCase(), ==, Text.f_LowerCase());
					DMibExpect(CJsonOrderedYaml::fs_FromStringYaml(Written), ==, Value);
					DMibExpect(CJsonOrderedYaml::fs_FromStringYaml(Written).f_ToStringYaml(), ==, Written);
				}
			};

			DMibTestCategory("FlowTrailingCommentWithoutLineBreak")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("[1, 2]\n");
				Value[0].f_Yaml().f_SetTrailingComment("# t");
				DMibExpect(Value.f_ToStringYamlFlow(), ==, "[1\n# t\n, 2]");
				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
			};

			DMibTestCategory("LongKeyProperties")
			{
				auto fText = [](ch8 _Character, umint _nCharacters)
					{
						NStr::CStr Text;
						Text.f_AddChars(_Character, _nCharacters);

						return Text;
					}
				;

				NStr::CStr Long = fText('x', 1100);
				NStr::CStr LongTag = "!" + Long;
				auto fCheck = [&](NStr::CStr const &_Case, NStr::CStr const &_Text, umint _nExplicitKeys)
					{
						DMibTestPath(_Case);

						auto Value = CJsonWithMeta::fs_FromStringYaml(_Text);
						auto Block = Value.f_ToStringYaml();
						DMibExpect(Block.f_Split("? ").f_GetLen(), ==, _nExplicitKeys + 1);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(Block), ==, Value);
						DMibExpect(CJsonWithMeta::fs_FromStringYaml(Block).f_ToStringYaml(), ==, Block);

						auto Flow = Value.f_ToStringYamlFlow();
						DMibExpect(Flow.f_Split("? ").f_GetLen(), ==, _nExplicitKeys + 1);
						DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Flow), ==, Value);
					}
				;

				fCheck("Anchor", "? &" + Long + " a\n: 1\n", 1);
				fCheck("Tag", "? " + LongTag + " a\n: 1\n", 1);
				fCheck("TagHandle", "%TAG " + LongTag + "! a\n---\n? " + LongTag + "!b a\n: 1\n", 1);
				fCheck("Alias", "1k: &" + Long + " a\n? *" + Long + "\n: 1\n", 1);

				// After the anchor changes, the short key replaces the long alias when measuring the implicit key.
				auto CopiedAlias = CJsonOrderedYaml::fs_FromStringYaml("k: &" + Long + " a\n? *" + Long + "\n: 1\n");
				CopiedAlias["k"] = 2;
				DMibExpect(CopiedAlias.f_ToStringYaml().f_EndsWith("\na: 1\n"), ==, true);
				fCheck("Short", "&a !t a: 1\nb: 3\n", 0);

				auto fAccepts = [&](NStr::CStr const &_Yaml)
					{
						try
						{
							CJsonWithoutMeta::fs_FromStringYaml(_Yaml);
						}
						catch (NStr::CExceptionParse const &_Exception)
						{
							DMibExpect(_Exception.f_GetErrorStr().f_Find("Use '?' when the YAML key, its properties and whitespace before ':' exceed 1024 characters"), >=, 0);

							return false;
						}

						return true;
					}
				;

				NStr::CStr NonASCII;
				for (umint iCharacter = 0; iCharacter < 1024; ++iCharacter)
					NonASCII += "\xc3\xa5";

				DMibExpect(fAccepts(fText('x', 1024) + ": 1\n"), ==, true);
				DMibExpect(fAccepts(NonASCII + ": 1\n"), ==, true);
				DMibExpect(fAccepts("\"" + fText('x', 1022) + "\": 1\n"), ==, true);
				DMibExpect(fAccepts("[" + fText('x', 1024) + ": 1]\n"), ==, true);
				DMibExpect(fAccepts("? " + fText('x', 1025) + "\n: 1\n"), ==, true);
				DMibExpect(fAccepts("[? " + fText('x', 1025) + " : 1]\n"), ==, true);

				auto fRefuses = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						DMibExpect(fAccepts(_Yaml), ==, false);
					}
				;

				fRefuses("Plain", fText('x', 1025) + ": 1\n");
				fRefuses("SpaceBeforeColon", fText('x', 1024) + " : 1\n");
				fRefuses("NonASCII", NonASCII + "x: 1\n");
				fRefuses("Quoted", "\"" + fText('x', 1023) + "\": 1\n");
				fRefuses("Properties", "&a " + fText('x', 1022) + ": 1\n");
				fRefuses("Compact", "- " + fText('x', 1025) + ": 1\n");
				fRefuses("FlowPair", "[" + fText('x', 1025) + ": 1]\n");

				// The parser applies the length limit to implicit block keys and pairs in flow sequences, but exempts flow mappings.
				DMibExpect(fAccepts("{" + fText('x', 1025) + ": 1}\n"), ==, true);
			};

			DMibTestCategory("UnprintableCharactersRead")
			{
				auto fError = [&](NStr::CStr const &_Yaml) -> NStr::CStr
					{
						try
						{
							CJsonWithMeta::fs_FromStringYaml(_Yaml);
						}
						catch (NStr::CExceptionParse const &_Exception)
						{
							return _Exception.f_GetErrorStr();
						}

						return {};
					}
				;

				// Place multibyte characters on both sides of the 64-byte scan boundary.
				for (umint nBefore : {umint(0), umint(1), umint(61), umint(62), umint(63), umint(64), umint(200)})
				{
					DMibTestPath("After {}"_f << nBefore);
					NStr::CStr Before = "a";
					Before.f_AddChars('b', nBefore);

					for (NStr::CStr const &Character : {"\x01", "\b", "\x0b", "\x1b", "\x1f"})
					{
						DMibTestPath("Control {}"_f << uint32(uch8(Character[0])));
						NStr::CStr const Expected = "Unescaped control character in YAML";
						NStr::CStr Text = Before + Character;

						DMibExpect(fError("a: " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: " + Text + "c\n").f_Find(Expected), >=, 0);
						DMibExpect(fError(Text + "c: 1\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: '" + Text + "'\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: \"" + Text + "\"\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: |\n  " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: 1 # " + Text + "\n").f_Find(Expected), >=, 0);
					}

					for (NStr::CStr const &Character : {"\x7f", "\xc2\x80", "\xc2\x9f", "\xef\xbb\xbf", "\xef\xbf\xbe", "\xef\xbf\xbf"})
					{
						DMibTestPath("Unprintable {}"_f << fg_Base64Encode(Character));
						NStr::CStr const Expected = "This character requires a quoted YAML scalar";
						NStr::CStr Text = Before + Character;

						DMibExpect(fError("a: " + Text + "c\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("[" + Text + ", 'b']\n").f_Find(Expected), >=, 0);
						DMibExpect(fError(Text + "c: 1\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: |\n  " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: 1 # " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: &" + Text + " 1\n"), !=, "");
						DMibExpect(fError("'" + Text + "': \"" + Text + "\" # " + Text + "\n").f_Find(Expected), >=, 0);

						CJsonWithoutMeta Quoted;
						Quoted[Text] = Text + Text;
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("'" + Text + "': '" + Text + Text + "'\n"), ==, Quoted);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("{\"" + Text + "\": \"" + Text + Text + "\"}\n"), ==, Quoted);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Quoted.f_ToStringYaml()), ==, Quoted);
					}

					for (NStr::CStr const &Character : {"\t", "\xc2\x85", "\xc2\xa0", "\xc3\xa5", "\xef\xbf\xbd", "\xf0\x9f\x98\x80"})
					{
						NStr::CStr Text = Before + Character + "c";
						DMibTestPath("Printable {}"_f << Text);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: " + Text + "\n")["a"].f_String(), ==, Text);
					}
				}

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\nb: c\x7f\n"), fs_MakeParseException("This character requires a quoted YAML scalar", 2, 5, 9));

				umint nWrong = 0;
				for (NStr::CStr const &Filler : {"b", "\xc3\xa5", "\xed\x95\x9c", "\xf0\x9f\x98\x80"})
				{
					for (umint nBefore = 0; nBefore < 200; ++nBefore)
					{
						NStr::CStr Before;
						Before.f_AddChars('a', 1 + nBefore % 5);
						while (Before.f_GetLen() < nBefore)
							Before += Filler;

						for
						(
							NStr::CStr const &After :
							{
								""
								, "c"
								, "\xc3\xa5"
								, "\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c\xed\x95\x9c"
							}
						)
						{
							nWrong += !fError(Before + After).f_IsEmpty();
							for (NStr::CStr const &Bad : {"\x80", "\xc3", "\xe2\x82", "\xed\xa0\x80", "\xf0\x9f\x98", "\xf5", "\x7f", "\xc2\x80", "\xef\xbb\xbf", "\xef\xbf\xbf", "\x01"})
								nWrong += fError(Before + Bad + After).f_IsEmpty();

							for (NStr::CStr const &Good : {"\xc2\x85", "\xc2\xa0", "\xe0\xa0\x80", "\xef\xbb\xbe", "\xef\xbf\xbd", "\xf4\x8f\xbf\xbf"})
								nWrong += !fError(Before + Good + After).f_IsEmpty();
						}
					}
				}
				DMibExpect(nWrong, ==, 0);

				// Quoted strings preserve invalid UTF-8 bytes for compatibility with the JSON reader.
				for
				(
					NStr::CStr const &Invalid :
					{
						"\x80"
						, "\xbf"
						, "\xc0\x80"
						, "\xc1\xbf"
						, "\xc3"
						, "\xe0\x80\x80"
						, "\xe2\x82"
						, "\xed\xa0\x80"
						, "\xed\xbf\xbf"
						, "\xf0\x80\x80\x80"
						, "\xf0\x9f\x98"
						, "\xf4\x90\x80\x80"
						, "\xf8\x88\x80\x80\x80"
						, "\xff"
					}
				)
				{
					DMibTestPath("Invalid {}"_f << fg_Base64Encode(Invalid));
					NStr::CStr const Expected = "Invalid UTF-8 outside a quoted YAML scalar";
					for (umint nBefore : {umint(0), umint(62), umint(63)})
					{
						DMibTestPath("After {}"_f << nBefore);
						NStr::CStr Text = "a";
						Text.f_AddChars('b', nBefore);
						Text += Invalid;

						DMibExpect(fError("a: " + Text + "c\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: 1 # " + Text + "\n").f_Find(Expected), >=, 0);
						DMibExpect(fError("a: |\n  " + Text + "\n").f_Find(Expected), >=, 0);

						CJsonWithoutMeta Value;
						Value["k" + Text] = Text;
						DMibExpect(Value.f_ToStringYaml(), ==, "\"k" + Text + "\": \"" + Text + "\"\n");
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Value.f_ToString(nullptr)), ==, Value);
					}
				}

				for
				(
					NStr::CStr const &Valid :
					{
						"\xc2\xa0"
						, "\xdf\xbf"
						, "\xe0\xa0\x80"
						, "\xed\x9f\xbf"
						, "\xee\x80\x80"
						, "\xef\xb7\x90"
						, "\xf0\x90\x80\x80"
						, "\xf4\x8f\xbf\xbf"
						, "\xed\x95\x9c\xea\xb8\x80"
					}
				)
				{
					DMibTestPath("Valid {}"_f << Valid);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("a: " + Valid + "\n")["a"].f_String(), ==, Valid);
					DMibExpect(CJsonWithoutMeta(Valid).f_ToStringYaml(), ==, Valid + "\n");
				}

				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("\xef\xbb\xbf" "a: 1\nb: 2\n"), ==, CJsonWithoutMeta::fs_FromStringYaml("a: 1\nb: 2\n"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("\xef\xbb\xbf---\na\n").f_String(), ==, "a");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("\xef\xbb\xbf").f_IsNull(), ==, true);

				auto Commented = CJsonWithMeta::fs_FromStringYaml("# a\nb: 1 # c\n");
				Commented["b"].f_Yaml().f_SetLineComment(" # c\x01\xc2\x80\xef\xbb\xbf" "d");
				Commented["b"].f_Yaml().f_SetTrailingComment("# e\x7f\n");
				DMibExpect(Commented.f_ToStringYaml(), ==, "# a\nb: 1 # c\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd" "d\n# e\xef\xbf\xbd\n");
			};

			DMibTestCategory("AliasExpansion")
			{
				// A two-element collection costs three nodes including the collection itself.
				auto Allowed = CJsonWithoutMeta::template fs_FromStringYaml<CYamlFewAliasNodes>("a: &a [1, 2]\nb: *a\nc: &c 1\nd: *c\ne: *c\n");
				DMibExpect(Allowed, ==, CJsonWithoutMeta::fs_FromString("{\"a\": [1, 2], \"b\": [1, 2], \"c\": 1, \"d\": 1, \"e\": 1}"));
				DMibExpectException
					(
						CJsonWithoutMeta::template fs_FromStringYaml<CYamlFewAliasNodes>("a: &a [1, 2]\nb: *a\nc: *a\n")
						, fs_MakeParseException("YAML alias exceeds the document expansion limit", 3, 6, 24)
					)
				;
				DMibExpectException
					(
						CJsonWithoutMeta::template fs_FromStringYaml<CYamlFewAliasNodes>("[&a {x: 1, y: 2}, *a, *a]")
						, fs_MakeParseException("YAML alias exceeds the document expansion limit", 1, 25, 24)
					)
				;

				// The 20,000 aliases cost 620,000 nodes, above the minimum allowance but within the limit for this input size.
				NStr::CStr Large = "- &a [0";
				for (umint iValue = 1; iValue < 30; ++iValue)
					Large += ", 0";
				Large += "]\n";
				for (umint iAlias = 0; iAlias < 20000; ++iAlias)
					Large += "- *a\n";

				auto LargeValue = CJsonWithoutMeta::fs_FromStringYaml(Large);
				DMibExpect(LargeValue.f_Array().f_GetLen(), ==, 20001);
				DMibExpect(LargeValue[20000], ==, LargeValue[0]);

				NStr::CStr Megabyte;
				Megabyte.f_AddChars('A', 1024 * 1024);
				auto fIsRefused = []<typename tf_CJson>(tf_CJson const &_Empty, NStr::CStr const &_Yaml, ch8 const *_pError)
					{
						try
						{
							tf_CJson::fs_FromStringYaml(_Yaml);
						}
						catch (NStr::CExceptionParse const &_Exception)
						{
							return _Exception.f_GetErrorStr().f_Find(_pError) >= 0;
						}

						return false;
					}
				;

				for (umint nAliases : {umint(20), umint(400)})
				{
					DMibTestPath("Aliases {}"_f << nAliases);
					NStr::CStr Aliases;
					NStr::CStr KeyAliases;
					NStr::CStr Tags;
					for (umint iAlias = 0; iAlias < nAliases; ++iAlias)
					{
						Aliases += "- *a\n";
						KeyAliases += "- *a : 1\n";
						Tags += "- !e!a 1\n";
					}

					ch8 const *pAliasError = "YAML alias exceeds the document expansion limit";
					NStr::CStr const Yamls[] =
						{
							"- &a !!binary " + Megabyte + "\n" + Aliases
							, "- {&a " + Megabyte + ": 1}\n" + Aliases
							, "- ? &a !t " + Megabyte + "\n" + Aliases
							, "- &a " + Megabyte + "\n" + Aliases
							, "- &a [" + Megabyte + "]\n" + Aliases
							, "- &a\n  ? " + Megabyte + "\n" + Aliases
							, "- &a !<" + Megabyte + "> 1\n" + Aliases
							, "- &a " + Megabyte + "\n" + KeyAliases
						}
					;
					for (auto const &Yaml : Yamls)
					{
						DMibTestPath("{} {}"_f << (&Yaml - Yamls) << Yaml.f_Left(10));
						DMibExpect(fIsRefused(CEJsonWithoutMeta(), Yaml, pAliasError), ==, nAliases == 400);
						DMibExpect(fIsRefused(CEJsonWithMeta(), Yaml, pAliasError), ==, nAliases == 400);
					}

					NStr::CStr Comment = "- &a\n  - 1 # " + Megabyte + "\n" + Aliases;
					DMibExpect(fIsRefused(CJsonWithMeta(), Comment, pAliasError), ==, nAliases == 400);
					DMibExpect(fIsRefused(CJsonWithoutMeta(), Comment, pAliasError), ==, false);

					NStr::CStr Prefix = "%TAG !e! !" + Megabyte + "\n---\n" + Tags;
					DMibExpect(fIsRefused(CEJsonWithoutMeta(), Prefix, "YAML tag prefix exceeds the document expansion limit"), ==, nAliases == 400);
				}

				NStr::CStr LongText = "- &a " + Megabyte + "\n- *a\n- *a\n";
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(LongText).f_ToStringYaml(), ==, LongText);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(LongText)[2].f_String(), ==, Megabyte);

				// Each new sequence adds one node around two copies of the previous sequence, giving 3, 7, 15, ... nodes after expansion.
				NStr::CStr Exponential = "a0: &a0 [x, x]\n";
				for (umint iLine = 1; iLine < 64; ++iLine)
					Exponential += NStr::CStr::CFormat("a{}: &a{} [*a{}, *a{}]\n") << iLine << iLine << (iLine - 1) << (iLine - 1);

				auto fCheckRefused = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						NStr::CStr Error;
						try
						{
							CJsonWithMeta::fs_FromStringYaml(_Yaml);
						}
						catch (NException::CException const &_Exception)
						{
							Error = _Exception.f_GetErrorStr();
						}
						DMibExpect(Error.f_Find("YAML alias exceeds the document expansion limit"), >=, 0);
					}
				;

				fCheckRefused("Exponential", Exponential);

				NStr::CStr Padding = "#";
				while (Padding.f_GetLen() < 300'000)
					Padding += "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
				fCheckRefused("PaddedExponential", Padding + "\n" + Exponential);
			};

			DMibTestCategory("CommentAfterBlockScalarIndentation")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty, NStr::CStr const &_Yaml, NStr::CStr const &_Expected)
					{
						DMibTestPath(_Case);
						tf_CJson Value = _Empty;
						Value = tf_CJson::fs_FromStringYaml(_Yaml);
						DMibExpect(Value.f_ToStringYaml(), ==, _Expected);

						auto Reparsed = tf_CJson::fs_FromStringYaml(_Expected);
						DMibExpect(Reparsed, ==, Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, _Expected);
					}
				;

				NStr::CStr Fuzzed = "a eral: |2\n  value}\nfolded:\n  # c\n  !foo\n  >1\n value\n";
				fCheck("NextKey", CJsonWithMeta(), Fuzzed, "a eral: |2\n  value}\n# c\nfolded: !foo >1\n value\n");
				fCheck("NextKeyEJson", CEJsonWithMeta(), Fuzzed, "a eral: |2\n  value}\n# c\nfolded: !foo \"value\\n\"\n");
				fCheck("NextEntry", CJsonWithMeta(), "- |\n    x\n  # c\n-\n    # d\n  y\n", "-\n  |\n    x\n# c\n# d\n- y\n");
				fCheck("NestedCollection", CJsonWithMeta(), "a:\n    b: |\n        x\n    # c\n\nd:\n        # e\n  1\n", "a:\n  b: |\n    x\n  # c\n\n# e\nd: 1\n");
				fCheck("NotAfterBlockScalar", CJsonWithMeta(), "a: 1\nd:\n        # e\n  1\n", "a: 1\n        # e\nd: 1\n");

				fCheck("Integer", CJsonWithMeta(), "!!int |-\n    42\n  # c\n", "!!int |-\n  42\n# c\n");
				fCheck("Float", CJsonWithMeta(), "!!float |-\n    1.5\n  # c\n", "!!float |-\n  1.5\n# c\n");
				fCheck("Boolean", CJsonWithMeta(), "!!bool |-\n    true\n  # c\n", "!!bool |-\n  true\n# c\n");
				fCheck("Null", CJsonWithMeta(), "!!null |-\n    null\n  # c\n", "!!null |-\n  null\n# c\n");
				fCheck("Binary", CEJsonWithMeta(), "!!binary |\n    AAAA\n  # c\n", "!!binary |-\n  AAAA\n# c\n");

				CEJsonWithMeta Binary = CEJsonWithMeta::fs_FromStringYaml("a:\n  b: !!binary AAAA\n    # c\n\nd: 1\n");
				Binary["a"]["b"].f_Yaml().f_SetTag("", "", "");
				Binary["a"]["b"].f_Yaml().f_SetScalarStyle(EYamlScalarStyle_Literal);
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Binary.f_ToStringYaml()), ==, Binary);
			};

			DMibTestCategory("TimestampFraction")
			{
				auto Value = CEJsonWithMeta::fs_FromStringYaml("- 2001-12-14T21:59:43.1Z\n- !!timestamp 2001-12-14T21:59:43.005Z\n- !!timestamp 2001-12-14T21:59:43.123456789Z\n- 1\n");
				DMibExpect(Value.f_ToStringYaml().f_Find("- !!timestamp 2001-12-14T21:59:43.005Z\n- !!timestamp 2001-12-14T21:59:43.123456789Z\n- 1\n"), >=, 0);
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
			};

			DMibTestCategory("TimestampNearestFraction")
			{
				struct CCase
				{
					ch8 const *m_pDecimals;
					uint64 m_Fraction;
				};

				// Adjacent decimals straddle the midpoint between two CTime ticks.
				CCase const Cases[] =
					{
						{".00000000000000000009", 1}
						, {".00000000000000000005", 0}
						, {".00000000000000000006", 1}
						, {".000000000000000000054", 0}
						, {".000000000000000000055", 1}
						, {".00000000000000000005421010865423237985", 0}
						, {".00000000000000000005421010865423237986", 1}
						, {".000000000000000000054210108654232379850", 0}
						, {".000000000000000000054210108654232379851", 1}
						, {".000000000000000000054210108654232379850744054012763041547733", 0}
						, {".000000000000000000054210108654232379850744054012763041547734", 1}
						, {".000000000000000000162", 1}
						, {".000000000000000000163", 2}
						, {".00000000000000000016263032596269713955", 1}
						, {".00000000000000000016263032596269713956", 2}
						, {".000000000000000000162630325962697139552", 1}
						, {".000000000000000000162630325962697139553", 2}
						, {".000000000000000000162630325962697139552232162038289124643200", 1}
						, {".000000000000000000162630325962697139552232162038289124643201", 2}
						, {".333333333333333333387", 3074457343919276490}
						, {".333333333333333333388", 3074457343919276491}
						, {".33333333333333333338754344198756571318", 3074457343919276490}
						, {".33333333333333333338754344198756571319", 3074457343919276491}
						, {".333333333333333333387543441987565713184", 3074457343919276490}
						, {".333333333333333333387543441987565713185", 3074457343919276491}
						, {".333333333333333333387543441987565713184077387346096374881066", 3074457343919276490}
						, {".333333333333333333387543441987565713184077387346096374881067", 3074457343919276491}
						, {".999999999999999999837", 9223372031757829468}
						, {".999999999999999999838", 9223372031757829469}
						, {".99999999999999999983736967403730286044", 9223372031757829468}
						, {".99999999999999999983736967403730286045", 9223372031757829469}
						, {".999999999999999999837369674037302860447", 9223372031757829468}
						, {".999999999999999999837369674037302860448", 9223372031757829469}
						, {".999999999999999999837369674037302860447767837961710875356799", 9223372031757829468}
						, {".999999999999999999837369674037302860447767837961710875356800", 9223372031757829469}
					}
				;
				for (auto const &Case : Cases)
				{
					DMibTestPath(NStr::CStr(Case.m_pDecimals));
					auto Time = CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp 2024-01-15T00:00:00{}Z\n"_f << Case.m_pDecimals).f_Date();
					DMibExpect(Time.f_GetFractionInt(), ==, Case.m_Fraction);
					DMibExpect(Time.f_GetSeconds(), ==, NTime::CTimeConvert::fs_CreateTime(2024, 1, 15).f_GetSeconds());
				}
			};

			DMibTestCategory("TimestampRoundsToNextSecond")
			{
				uint64 const LastFraction = NTime::NPrivate::CConst::mc_FractionDividend - 1;
				auto fTime = [](NStr::CStr const &_Text)
					{
						return CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp " + _Text + "\n").f_Date();
					}
				;
				auto fCheck = [&](NStr::CStr const &_Text, NTime::CTime const &_Second, uint64 _Fraction)
					{
						DMibTestPath(_Text);
						auto Time = fTime(_Text);
						DMibExpect(Time.f_GetSeconds(), ==, _Second.f_GetSeconds());
						DMibExpect(Time.f_GetFractionInt(), ==, _Fraction);
						CEJsonWithoutMeta Value;
						Value.f_Date() = Time;
						DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml()).f_Date(), ==, Time);
					}
				;

				// Half a CTime tick is about 5.4e-20 seconds.
				auto First = fTime("2024-01-15T00:00:00Z");
				auto Second = fTime("2024-01-15T00:00:01Z");
				fCheck("2024-01-15T00:00:00.9999999999999999999Z", First, LastFraction);
				fCheck("2024-01-15T00:00:00.99999999999999999994Z", First, LastFraction);
				fCheck("2024-01-15T00:00:00.99999999999999999995Z", Second, 0);
				fCheck("2024-01-15T00:00:00.99999999999999999999Z", Second, 0);
				fCheck("2024-01-15T00:00:00.99999999999999999995+01:00", fTime("2024-01-14T23:00:01Z"), 0);
				fCheck("2024-12-31T23:59:59.99999999999999999995Z", fTime("2025-01-01T00:00:00Z"), 0);
				fCheck("-0400-12-31T23:59:59.99999999999999999995Z", fTime("-0399-01-01T00:00:00Z"), 0);

				auto LastSecond = NTime::CTime::fs_Create(NTime::CTime::fs_EndOfTime().f_GetSeconds(), 0);
				CEJsonWithoutMeta Last;
				Last.f_Date() = LastSecond;
				auto LastText = Last.f_ToStringYaml().f_Replace("!!timestamp ", "").f_Replace("Z\n", "");
				fCheck(LastText + ".99999999999999999994Z", LastSecond, LastFraction);
				DMibExpectException(fTime(LastText + ".99999999999999999995Z"), DMibErrorInstance("YAML timestamp outside the range of CTime"));

				auto BeforeLastSecond = NTime::CTime::fs_Create(LastSecond.f_GetSeconds() - 1, 0);
				Last.f_Date() = BeforeLastSecond;
				LastText = Last.f_ToStringYaml().f_Replace("!!timestamp ", "").f_Replace("Z\n", "");
				fCheck(LastText + ".99999999999999999995Z", LastSecond, 0);

				auto FirstSecond = NTime::CTime::fs_Create(NTime::CTime::fs_StartOfTime().f_GetSeconds(), 0);
				Last.f_Date() = FirstSecond;
				LastText = Last.f_ToStringYaml().f_Replace("!!timestamp ", "").f_Replace("Z\n", "");
				fCheck(LastText + ".99999999999999999995Z", NTime::CTime::fs_Create(FirstSecond.f_GetSeconds() + 1, 0), 0);
			};

			DMibTestCategory("UserTypeScalarPayload")
			{
				auto fCheck = [&]<typename tf_CJson>(tf_CJson const &_Empty, NStr::CStr const &_Text, NStr::CStr const &_Payload, NStr::CStr const &_Written)
					{
						DMibTestPath("{} {}"_f << _Text << tf_CJson::mc_bPreserveYamlMetadata);
						auto Value = tf_CJson::fs_FromStringYaml("a: !t " + _Text + "\n");
						DMibExpect(Value["a"].f_UserType().m_Type, ==, "t");
						DMibExpect(Value["a"].f_UserType().m_Value, ==, decltype(_Empty.f_ToJson())::fs_FromString(_Payload));
						DMibExpect(Value.f_ToStringYaml(), ==, "a: !t" + _Written + "\n");
						DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				auto fCheckBoth = [&](NStr::CStr const &_Text, NStr::CStr const &_Payload, NStr::CStr const &_Written)
					{
						fCheck(CEJsonWithoutMeta(), _Text, _Payload, _Written);
						fCheck(CEJsonWithMeta(), _Text, _Payload, _Written);
					}
				;

				fCheckBoth("42", "42", " 42");
				fCheckBoth("\"42\"", "\"42\"", " \"42\"");
				fCheckBoth("1.5", "1.5", " 1.5");
				fCheckBoth("true", "true", " true");
				fCheckBoth("\"true\"", "\"true\"", " \"true\"");
				fCheckBoth("0x1F", "31", " 31");
				fCheckBoth("null", "null", "");
				fCheckBoth("\"null\"", "\"null\"", " \"null\"");
				fCheckBoth("\"\"", "\"\"", " \"\"");
				fCheckBoth("b c", "\"b c\"", " b c");
			};

			DMibTestCategory("UserTypeCoreTagName")
			{
				CEJsonWithMeta Value;
				Value.f_UserType().m_Type = "tag:yaml.org,2002:int";
				Value.f_UserType().m_Value = "v";
				DMibExpectException(Value.f_ToStringYaml(), DMibErrorInstance("The user type name matches a built-in tag in Malterlib's YAML parser"));
			};

			DMibTestCategory("ExactFloats")
			{
				auto fCheck = [&](NStr::CStr const &_Text, NStr::CStr const &_Written)
					{
						DMibTestPath(_Text);
						auto Value = CJsonWithoutMeta::fs_FromStringYaml(_Text);
						DMibExpect(Value.f_IsFloat(), ==, true);
						DMibExpect(Value.f_ToStringYaml("  ", EJsonDialectFlag_HighPrecisionFloat), ==, _Written + "\n");
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(_Written), ==, Value);
					}
				;

				fCheck("0.1", "0.1");
				fCheck("0.30000000000000004", "0.30000000000000004");
				fCheck("0.1000000000000000055511151231257827021181583404541015625", "0.1");
				fCheck("1e3", "1000.0");
				fCheck("-0.0", "-0.0");
				fCheck("100000000000000000000.0", "1e20");
				fCheck("1e21", "1e21");
				fCheck("0.000001", "1e-6");
				fCheck("0.0000001", "1e-7");
				fCheck("5e-324", "5e-324");
				fCheck("1.7976931348623157e308", "1.7976931348623157e308");

				// The exact midpoint rounds to even. One more decimal digit can put the value above it.
				fCheck("9007199254740993.0", "9007199254740992.0");
				fCheck("9007199254740993.00000000000000000000000000000000000000000000001", "9007199254740994.0");
				fCheck("9007199254740995.0", "9007199254740996.0");
			};

			DMibTestCategory("ExactTimestamps")
			{
				auto fCheck = [&](NStr::CStr const &_Case, NTime::CTime const &_Time, NStr::CStr const &_Written)
					{
						DMibTestPath(_Case);
						DMibExpect(fg_FormatYamlTimestamp(_Time), ==, _Written);

						CEJsonWithoutMeta Value;
						Value.f_Date() = _Time;
						DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);
					}
				;

				for (uint64 Milliseconds : {uint64(0), uint64(5), uint64(100), uint64(999), uint64(1705320000123)})
				{
					DMibTestPath("Milliseconds {}"_f << Milliseconds);
					auto Time = NTime::CTimeConvert::fs_FromUnixMilliseconds(Milliseconds);
					auto Text = fg_FormatYamlTimestamp(Time);
					DMibExpect(Text.f_GetLen(), <=, 24);
					DMibExpect(CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp " + Text).f_Date(), ==, Time);
				}

				// The nearest CTime tick can differ from the EJSON millisecond conversion. Trailing zeros distinguish the two readings.
				uint64 const Dividend = NTime::NPrivate::CConst::mc_FractionDividend;
				uint64 const TwoMilliseconds = (Dividend / 1000 * 2) + (Dividend % 1000 * 2 + 500) / 1000;
				DMibExpect(NTime::CTimeConvert::fs_FromUnixMilliseconds(2).f_GetFractionInt(), !=, TwoMilliseconds);
				fCheck("TwoMilliseconds", NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, TwoMilliseconds), "2024-01-15T12:00:59.0020000000000000000Z");
				auto HalfSecond = NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, (Dividend + 1) / 2);
				DMibExpect(HalfSecond, !=, CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp 2024-01-15T12:00:59.5Z").f_Date());
				fCheck("HalfSecond", HalfSecond, "2024-01-15T12:00:59.5000000000000000000Z");
				fCheck("SameTextWithFewerDecimals", CEJsonWithoutMeta::fs_FromStringYaml("!!timestamp 2024-01-15T12:00:59.002000Z").f_Date(), "2024-01-15T12:00:59.002Z");

				umint nDifferent = 0;
				for (uint64 Milliseconds = 1; Milliseconds < 1000; ++Milliseconds)
				{
					uint64 Nearest = (Dividend / 1000 * Milliseconds) + (Dividend % 1000 * Milliseconds + 500) / 1000;
					for (uint64 Fraction : {Nearest - 1, Nearest, Nearest + 1, NTime::CTimeConvert::fs_FromUnixMilliseconds(Milliseconds).f_GetFractionInt()})
					{
						auto Time = NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, Fraction);
						nDifferent += fg_ParseYamlTimestamp(fg_FormatYamlTimestamp(Time)) != Time;
					}
				}
				DMibExpect(nDifferent, ==, 0);

				fCheck("Fraction", NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, 1), "2024-01-15T12:00:59.0000000000000000001Z");
				uint64 const EndSeconds = NTime::CTime::fs_EndOfTime().f_GetSeconds();
				fCheck("StartOfTime", NTime::CTime::fs_StartOfTime(), "-7514938706-11-23T00:00:00Z");
				fCheck("EndOfTime", NTime::CTime::fs_EndOfTime(), "577039110548-10-01T07:00:14.9999999999999999999Z");
				for (uint64 Distance : {uint64(0), uint64(1), uint64(86400), uint64(40) * 86400, uint64(400) * 86400, uint64(500) * 366 * 86400})
				{
					for (uint64 Seconds : {Distance, EndSeconds - Distance})
					{
						DMibTestPath("Seconds {}"_f << Seconds);
						for (uint64 Fraction : {uint64(0), uint64(5), Dividend - 1})
						{
							DMibTestPath("Fraction {}"_f << Fraction);
							auto Time = NTime::CTime::fs_Create(Seconds, Fraction);
							DMibExpect(fg_ParseYamlTimestamp(fg_FormatYamlTimestamp(Time)), ==, Time);
						}
					}
				}

				DMibExpect(fg_ParseYamlTimestamp("-7514938706-11-22T23:00:00-01"), ==, NTime::CTime::fs_StartOfTime());
				DMibExpect(fg_ParseYamlTimestamp("577039110548-10-01T08:00:14+01"), ==, NTime::CTime::fs_Create(EndSeconds));

				fCheck("LargeYear", NTime::CTimeConvert::fs_CreateTime(12345, 1, 2, 3, 4, 5), "12345-01-02T03:04:05Z");
				fCheck("NegativeYear", NTime::CTimeConvert::fs_CreateTime(-44, 3, 15, 0, 0, 0), "-0044-03-15T00:00:00Z");
			};

			DMibTestCategory("UserTypeWithTaggedPayload")
			{
				auto fCheck = [&]<typename tf_CJson>(NStr::CStr const &_Case, tf_CJson const &_Empty, NStr::CStr const &_Payload, NStr::CStr const &_Written)
					{
						DMibTestPath(_Case);
						using CPlainJson = decltype(_Empty.f_ToJson());
						NStr::CStr UserType = "{\"$type\": \"t\", \"$value\": ";

						tf_CJson Value = _Empty;
						Value["a"] = tf_CJson::fs_FromJson(CPlainJson::fs_FromString(UserType + _Payload + "}"));

						DMibExpect(Value.f_ToStringYaml(), ==, "a: !t " + _Written + "\n");
						DMibExpect(tf_CJson::fs_FromStringYaml(Value.f_ToStringYaml()), ==, Value);

						DMibExpect(Value.f_ToStringYamlFlow(), ==, "{a: !t " + _Written + "}");
						DMibExpect(tf_CJson::fs_FromStringYamlFlow(Value.f_ToStringYamlFlow()), ==, Value);
					}
				;

				fCheck("Date", CEJsonWithoutMeta(EJsonType_Object), "{\"$date\": 5}", "{$date: 5}");
				fCheck("DateWithMetadata", CEJsonWithMeta(EJsonType_Object), "{\"$date\": 5}", "{$date: 5}");
				fCheck("Binary", CEJsonWithoutMeta(EJsonType_Object), "{\"$binary\": \"AAEC\"}", "{$binary: AAEC}");
				fCheck("BinaryWithMetadata", CEJsonWithMeta(EJsonType_Object), "{\"$binary\": \"AAEC\"}", "{$binary: \"AAEC\"}");
				fCheck("UserType", CEJsonWithoutMeta(EJsonType_Object), "{\"$type\": \"b\", \"$value\": 1}", "{$type: b, $value: 1}");
				fCheck("UserTypeWithMetadata", CEJsonWithMeta(EJsonType_Object), "{\"$type\": \"b\", \"$value\": 1}", "{$type: \"b\", $value: 1}");

				auto Nested = CEJsonWithMeta::fs_FromJson(CJsonWithMeta::fs_FromString("{\"$type\": \"t\", \"$value\": [{\"$date\": 5}]}"));
				DMibExpect(CEJsonWithMeta::fs_FromStringYaml(Nested.f_ToStringYaml()), ==, Nested);
			};

			DMibTestCategory("CommentsAfterDocumentEndMarker")
			{
				auto Mapping = CJsonWithMeta::fs_FromStringYaml("useGitIgnore: true\n... # end\n# footer\n");
				Mapping["useGitIgnore"] = false;
				DMibExpect(Mapping.f_ToStringYaml(), ==, "useGitIgnore: false\n# end\n# footer\n");

				auto EndsWithBlockScalar = CJsonWithMeta::fs_FromStringYaml("keep: |+\n\n...\n  # text\n");
				DMibExpect(EndsWithBlockScalar.f_ToStringYaml(), ==, "keep: |+\n  \n# text\n");
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(EndsWithBlockScalar.f_ToStringYaml()), ==, EndsWithBlockScalar);

				auto Scalar = CJsonWithMeta::fs_FromStringYaml("text # c\n# t\n... # end\n# footer\n...\n# last\n");
				DMibExpect(Scalar.f_ToStringYaml(), ==, "text # c\n# t\n# end\n# footer\n# last\n");

				auto EmptyLines = CJsonWithMeta::fs_FromStringYaml("--- |+\n\n\n...\n# c\n");
				DMibExpect(EmptyLines.f_ToStringYaml(), ==, "\"\\n\\n\"\n# c\n");

				auto Flow = CJsonWithMeta::fs_FromStringYamlFlow("[1, 2]\n...\n# footer\n");
				DMibExpect(Flow.f_ToStringYaml(), ==, "[1, 2]\n# footer\n");
			};

			DMibTestCategory("FlowOnlyRootChecks")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("foo # note: x\n").f_String(), ==, "foo");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'a: b'\n").f_String(), ==, "a: b");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- |\n  x\n"), fs_MakeParseException("Block-style YAML is not allowed in this context", 1, 5, 4));
			};

			DMibTestCategory("MarkersAfterPropertiesAndMappings")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n--- b: 2\n"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 5));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n&b\n...\n").f_String(), ==, "");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n&b\n---\nx\n"), fs_MakeParseException("Expected end of input after one YAML document", 3, 1, 13));
			};

			DMibTestCategory("LessIndentedContinuation")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n bar\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": \"foo bar\"}"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("x:\n    &a\n  b: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"x\": {\"b\": 1}}"));
			};

			DMibTestCategory("SequenceEntryCollectionWithoutProperties")
			{
				auto FromJson = CJsonWithMeta::fs_FromString("[{\"a\": 1}, [1]]");
				DMibExpect(FromJson.f_ToStringYaml().f_Find(" \n"), <, 0);

				auto FromYaml = CJsonWithMeta::fs_FromStringYaml("-\n  a: 1\n");
				auto Generated = FromYaml.f_ToStringYaml();
				DMibExpect(Generated.f_Find(" \n"), <, 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Generated).f_ToStringYaml(), ==, Generated);
			};

			DMibTestCategory("SequenceItemAndContentComments")
			{
				auto Value = CJsonWithMeta::fs_FromStringYaml("- x\n# item\n- !!str\n  # between\n  foo\n");
				DMibExpect(Value, ==, CJsonWithMeta::fs_FromString("[\"x\", \"foo\"]"));

				auto const &LeadingComment = Value[1].f_Yaml().f_LeadingComment();
				DMibExpect(LeadingComment.f_Find("# item"), >=, 0);
				DMibExpect(LeadingComment.f_Find("# between"), >, LeadingComment.f_Find("# item"));

				auto Generated = Value.f_ToStringYaml();
				DMibExpect(Generated.f_Find("# item"), >=, 0);
				DMibExpect(Generated.f_Find("# between"), >=, 0);
			};

			DMibTestCategory("PlainKeyFirstCharacter")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(",x: 1\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n@b: 2\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 2, 1, 5));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("- %x: 1\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("{@x: 1}"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 2, 1));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("-x: 1\n"), ==, CJsonWithoutMeta::fs_FromString("{\"-x\": 1}"));
			};

			DMibTestCategory("KeyCommentBeforeCollectionProperties")
			{
				auto fCheckRoundTrip = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);
						auto Generated = Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find("# c &"), <, 0);
						DMibExpect(Generated.f_Find("# c !"), <, 0);

						auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
						DMibExpect(Reparsed, ==, Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
					}
				;

				fCheckRoundTrip("Anchor", "a: # c\n  &x\n  b: 1\nz: *x\n");
				fCheckRoundTrip("Tag", "a: # c\n  !t\n  b: 1\n");
				fCheckRoundTrip("AnchorSequence", "a: # c\n  &x\n  - 1\nz: *x\n");
			};

			DMibTestCategory("FlowOnlyTrailingWhiteSpace")
			{
				DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYamlFlow("--- &a\n   ").f_IsNull());
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n  ").f_String(), ==, "");
				DMibExpectTrue(CJsonWithoutMeta::fs_FromStringYaml("--- &a\n   ").f_IsNull());
			};

			DMibTestCategory("TagAndAnchorOnBlockCollection")
			{
				auto fCheckRoundTrip = [&](NStr::CStr const &_Case, NStr::CStr const &_Yaml)
					{
						DMibTestPath(_Case);
						auto Value = CJsonWithMeta::fs_FromStringYaml(_Yaml);

						auto Generated = Value.f_ToStringYaml();
						DMibExpect(Generated.f_Find("!t &a"), >=, 0);
						DMibExpect(Generated.f_Find(" \n"), <, 0);

						auto Reparsed = CJsonWithMeta::fs_FromStringYaml(Generated);
						DMibExpect(Reparsed, ==, Value);
						DMibExpect(Reparsed.f_ToStringYaml(), ==, Generated);
					}
				;

				fCheckRoundTrip("Root", "--- !t &a\nb: 1\n");
				fCheckRoundTrip("MappingValue", "x: !t &a\n  b: 1\n");

				auto Root = CJsonWithMeta::fs_FromStringYaml("--- !t &a\nb: 1\n");
				DMibExpect(Root.f_Yaml().f_Anchor(), ==, "a");
				DMibExpect(Root.f_Yaml().f_TagResolved(), ==, "!t");

				auto MappingValue = CJsonWithMeta::fs_FromStringYaml("x: !t &a\n  b: 1\n");
				auto pXValue = MappingValue.f_GetMember("x");
				DMibAssertTrue(pXValue != nullptr);
				if (pXValue)
				{
					DMibExpect(pXValue->f_Yaml().f_Anchor(), ==, "a");
					DMibExpect(pXValue->f_Yaml().f_TagResolved(), ==, "!t");
				}
			};

			DMibTestCategory("Block")
			{
				NStr::CStr Text =
					"name: test\n"
					"enabled: true\n"
					"items:\n"
					"  - 1\n"
					"  - 2\n"
					"nested:\n"
					"  value: ok\n"
				;
				auto Json = CJsonWithoutMeta::fs_FromStringYamlBlock(Text);
				DMibExpect(Json["name"].f_String(), ==, "test");
				DMibExpect(Json["enabled"].f_Boolean(), ==, true);
				DMibExpect(Json["items"][0].f_Integer(), ==, 1);
				DMibExpect(Json["items"][1].f_Integer(), ==, 2);
				DMibExpect(Json["nested"]["value"].f_String(), ==, "ok");

				if constexpr (tf_bOrdered)
					DMibExpect(Json.f_ToStringYaml(), ==, Text);
				else
				{
					DMibExpect
						(
							Json.f_ToStringYaml()
							, ==
							, "enabled: true\n"
							"items:\n"
							"  - 1\n"
							"  - 2\n"
							"name: test\n"
							"nested:\n"
							"  value: ok\n"
						)
					;
				}
				DMibExpect(CJsonWithMeta::fs_FromStringYamlBlock(Text).f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Block);

				for (NStr::CStr const &Empty : {"[]\n", "{}\n", "a: []\n", "a: {}\n", "- []\n- {}\n", "a:\n  - []\n  - {}\n"})
				{
					DMibTestPath("Empty {}"_f << Empty);
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlBlock(Empty), ==, CJsonWithoutMeta::fs_FromStringYaml(Empty));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlBlock(Empty).f_ToStringYaml(), ==, Empty);
					DMibExpect(CJsonWithMeta::fs_FromStringYamlBlock(Empty).f_ToStringYaml(), ==, Empty);
				}
				DMibExpect(CEJsonWithMeta::fs_FromStringYamlBlock("a: !t []\nb: &b {}\n").f_ToStringYaml(), ==, "a: !t []\nb: &b {}\n");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlBlock("a: [ \t] # c\n")["a"].f_Array().f_IsEmpty(), ==, true);

				auto Extended = CJsonWithMeta::fs_FromStringYamlBlock("a: &a []\nb: {}\n");
				Extended["a"].f_Insert(1);
				Extended["b"]["c"] = 2;
				DMibExpect(CJsonWithMeta::fs_FromStringYamlBlock(Extended.f_ToStringYaml()), ==, Extended);

				ch8 const *pFlowError = "Flow-style YAML is not allowed in this context";
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("a: [1]\n"), fs_MakeParseException(pFlowError, 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("a: [[]]\n"), fs_MakeParseException(pFlowError, 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("a: {b: 1}\n"), fs_MakeParseException(pFlowError, 1, 4, 3));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("a: [}\n"), fs_MakeParseException(pFlowError, 1, 4, 3));

				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlBlock("'42': ok\n")["42"].f_String(), ==, "ok");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("a: 1\na: 2\n"), fs_MakeParseException("Duplicate YAML mapping key", 2, 1, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlBlock("42: value\n"), fs_MakeParseException("YAML mapping key must be a string", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("{a: 1, a: 2}"), fs_MakeParseException("Duplicate YAML mapping key", 1, 8, 7));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("{true: value}"), fs_MakeParseException("YAML mapping key must be a string", 1, 2, 1));
			};

			DMibTestCategory("CollectionComments")
			{
				auto Trailing = CJsonWithMeta::fs_FromStringYamlFlow("[A, B, # keep B\n]");
				DMibExpectTrue(Trailing.f_ToStringYamlFlow().f_Find("# keep B") >= 0);
				auto Mapping = CJsonWithMeta::fs_FromStringYamlFlow("{a: 1, # keep a\n}");
				DMibExpectTrue(Mapping.f_ToStringYamlFlow().f_Find("# keep a") >= 0);

				auto Numbers = CJsonWithMeta::fs_FromStringYamlFlow("[1,\n# count\n]");
				auto Reloaded = CJsonWithMeta::fs_FromStringYamlFlow(Numbers.f_ToStringYamlFlow());
				DMibExpect(Reloaded[0].f_Integer(), ==, 1);
				DMibExpectTrue(Reloaded[0].f_Yaml().f_TrailingComment().f_Find("# count") >= 0);
				DMibExpect(CJsonWithMeta::fs_FromStringYamlFlow(Mapping.f_ToStringYamlFlow())["a"].f_Integer(), ==, 1);

				auto CompactCount = CJsonWithMeta::fs_FromStringYaml("- count: 1\n  # count\n- Other\n");
				auto CountFlow = CJsonWithMeta::fs_FromStringYamlFlow(CompactCount.f_ToStringYamlFlow());
				DMibExpect(CountFlow[0]["count"].f_Integer(), ==, 1);

				auto Multi = CJsonWithMeta::fs_FromStringYaml("{message: \"first\\nsecond\", # note\n  # more\n}");
				auto Block = Multi.template f_ToStringYamlContext<NYaml::CBlockOnlyParseContext>();
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(Block)["message"].f_String(), ==, "first\nsecond");
				DMibExpectTrue(Block.f_Find("# more") >= 0);

				auto MultiReloaded = CJsonWithMeta::fs_FromStringYamlFlow(Multi.f_ToStringYamlFlow());
				auto AfterFlow = MultiReloaded.template f_ToStringYamlContext<NYaml::CBlockOnlyParseContext>();
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(AfterFlow)["message"].f_String(), ==, "first\nsecond");
				DMibExpectTrue(AfterFlow.f_Find("# more") >= 0);

				auto Sequence = CJsonWithMeta::fs_FromStringYamlFlow("[\"first\\nsecond\", # note: text\n]");
				auto SequenceReloaded = CJsonWithMeta::fs_FromStringYamlFlow(Sequence.f_ToStringYamlFlow());
				auto SequenceBlock = SequenceReloaded.template f_ToStringYamlContext<NYaml::CBlockOnlyParseContext>();
				DMibExpectTrue(SequenceBlock.f_Find("# note: text") >= 0);
				DMibExpect(SequenceBlock.f_Find("# note: text"), ==, SequenceBlock.f_FindReverse("# note: text"));
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(SequenceBlock)[0].f_String(), ==, "first\nsecond");

				auto FieldNote = CJsonWithMeta::fs_FromStringYamlFlow("{a: \"one\"\n  # describes a\n, b: \"two\"}");
				auto AsBlock = FieldNote.template f_ToStringYamlContext<NYaml::CBlockOnlyParseContext>();
				auto Reparsed = CJsonWithMeta::fs_FromStringYamlBlock(AsBlock);
				DMibExpectTrue(Reparsed["a"].f_Yaml().f_TrailingComment().f_Find("# describes a") >= 0);
				DMibExpectTrue(Reparsed["b"].f_Yaml().f_LeadingComment().f_IsEmpty());

				auto Literal = CJsonWithMeta::fs_FromStringYamlBlock("settings:\n    message: |-\n        first\n    # note\n\n    enabled: true\n");
				DMibExpect(CJsonWithMeta::fs_FromStringYamlBlock(Literal.f_ToStringYaml())["settings"]["message"].f_String(), ==, "first");
				DMibExpectTrue(Literal.f_ToStringYaml().f_Find("# note") >= 0);

				auto Steps = CJsonWithMeta::fs_FromStringYaml("send: # macro\n  # outer\n  [\n    # inner\n    A, B\n  ]\n");
				DMibExpectTrue(Steps.f_ToStringYaml().f_Find("# outer") >= 0);
				DMibExpectTrue(Steps.f_ToStringYaml().f_Find("# inner") >= 0);

				auto Forward = CJsonWithMeta::fs_FromStringYamlBlock("- table: Everyday\n  when: Home\n  # fallback\n- Other\n");
				DMibExpect(Forward[0]["when"].f_Yaml().f_TrailingComment(), ==, "# fallback\n");
				DMibExpectTrue(Forward.f_ToStringYaml().f_Find("# fallback") >= 0);
			};

			DMibTestCategory("SameIndentSequence")
			{
				auto Json = CJsonWithoutMeta::fs_FromStringYaml
					(
						"OAuth:\n"
						"  AllowedEmailDomains:\n"
						"  - example.com\n"
						"  AllowedEmails: []\n"
						"  Providers:\n"
						"    Microsoft:\n"
						"      Enabled: true\n"
					)
				;
				DMibExpect(Json["OAuth"]["AllowedEmailDomains"][0].f_String(), ==, "example.com");
				DMibExpect(Json["OAuth"]["AllowedEmails"].f_IsArray(), ==, true);
				DMibExpect(Json["OAuth"]["Providers"]["Microsoft"]["Enabled"].f_Boolean(), ==, true);

				auto Root = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"items:\n"
						"- 1\n"
						"- 2\n"
						"name: test\n"
					)
				;
				DMibExpect(Root["items"][0].f_Integer(), ==, 1);
				DMibExpect(Root["items"][1].f_Integer(), ==, 2);
				DMibExpect(Root["name"].f_String(), ==, "test");

				auto Compact = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"providers:\n"
						"- id: github\n"
						"  repositories:\n"
						"  - \"*\"\n"
						"  root: x\n"
						"- id: two\n"
					)
				;
				DMibExpect(Compact["providers"][0]["repositories"][0].f_String(), ==, "*");
				DMibExpect(Compact["providers"][0]["root"].f_String(), ==, "x");
				DMibExpect(Compact["providers"][1]["id"].f_String(), ==, "two");

				auto Commented = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"list: # comment\n"
						"- 1\n"
					)
				;
				DMibExpect(Commented["list"][0].f_Integer(), ==, 1);

				auto Siblings = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"items:\n"
						"-\n"
						"- a\n"
					)
				;
				DMibExpect(Siblings["items"].f_Array().f_GetLen(), ==, umint(2));
				DMibExpect(Siblings["items"][0].f_IsNull(), ==, true);
				DMibExpect(Siblings["items"][1].f_String(), ==, "a");

				auto SiblingComment = CJsonWithMeta::fs_FromStringYamlBlock("a:\n- 1\n# next field\nb: 2\n");
				DMibExpect(SiblingComment.f_ToStringYaml(), ==, "a:\n  - 1\n# next field\nb: 2\n");

				auto Distinct = CJsonWithMeta::fs_FromStringYamlBlock("a:\n- 1\n# key\nb:\n  # value\n  2\n");
				DMibExpect(Distinct.f_ToStringYaml(), ==, "a:\n  - 1\n# key\n# value\nb: 2\n");

				auto Notes = CJsonWithMeta::fs_FromStringYamlBlock("a: 1\n# key\nb:\n\n  # value\n\n  2\n");
				auto Reloaded = CJsonWithMeta::fs_FromStringYamlBlock(Notes.f_ToStringYaml());
				DMibExpect(Reloaded["b"].f_Yaml().f_LeadingComment(), ==, "# key\n# value\n");

				auto Nested = CJsonWithMeta::fs_FromStringYamlBlock("- items:\n  - one\n  # key\n  next:\n    # value\n    true\n");
				DMibExpect(Nested[0]["next"].f_Yaml().f_LeadingComment(), ==, "    # value\n");

				auto Split = CJsonWithMeta::fs_FromStringYamlBlock("a:\n- 1\n# item\n\n# next field\nb: 2\n");
				DMibExpect(Split["a"][0].f_Yaml().f_TrailingComment(), ==, "# item\n\n");
				DMibExpect(Split["b"].f_Yaml().f_LeadingComment(), ==, "# next field\n");

				auto CompactNote = CJsonWithMeta::fs_FromStringYamlBlock("- items:\n  - one\n  # item\n\n  enabled: true\n");
				DMibExpect(CompactNote[0]["items"][0].f_Yaml().f_TrailingComment(), ==, "  # item\n\n");

				auto Deep = CJsonWithMeta::fs_FromStringYamlBlock("settings:\n        commands:\n        - |-\n          echo hello\n        # enable\n        enabled: true\n");
				auto Shallow = CJsonWithMeta::fs_FromStringYamlBlock(Deep.f_ToStringYaml());
				DMibExpect(Shallow["settings"]["commands"][0].f_String(), ==, "echo hello");

				auto Tagged = CEJsonWithMeta::fs_FromStringYamlBlock("settings:\n        commands: !Steps\n        - |-\n          echo hello\n        # enable\n        enabled: true\n");
				auto TaggedReloaded = CEJsonWithMeta::fs_FromStringYamlBlock(Tagged.f_ToStringYaml());
				DMibExpect(TaggedReloaded["settings"]["commands"].f_UserType().m_Value[0].f_String(), ==, "echo hello");

				auto CompactDeep = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"settings:\n"
						"        - commands:\n"
						"          - |-\n"
						"            echo hello\n"
						"          # enable\n"
						"          enabled: true\n"
					)
				;
				auto CompactShallow = CJsonWithMeta::fs_FromStringYamlBlock(CompactDeep.f_ToStringYaml());
				DMibExpect(CompactShallow["settings"][0]["commands"][0].f_String(), ==, "echo hello");
				DMibExpectTrue(CompactShallow.f_ToStringYaml().f_Find("# enable") >= 0);

				auto EndMarker = CJsonWithMeta::fs_FromStringYamlBlock("- 1\n# item\n\n...\n");
				DMibExpect(EndMarker[0].f_Yaml().f_TrailingComment(), ==, "# item\n\n");

				auto WithMeta = CJsonWithMeta::fs_FromStringYamlBlock("a:\n- 1\nb: 2\n");
				DMibExpect(WithMeta["a"][0].f_Integer(), ==, 1);
				DMibExpect(WithMeta["b"].f_Integer(), ==, 2);
				DMibExpect(CJsonWithMeta::fs_FromStringYamlBlock(WithMeta.f_ToStringYaml()), ==, WithMeta);
			};

			DMibTestCategory("BlockScalars")
			{
				auto Literal = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"text: |\n"
						"  hello\n"
						"  world\n"
					)
				;
				DMibExpect(Literal["text"].f_String(), ==, "hello\nworld\n");

				auto Folded = CJsonWithoutMeta::fs_FromStringYamlBlock
					(
						"text: >\n"
						"  hello\n"
						"  world\n"
					)
				;
				DMibExpect(Folded["text"].f_String(), ==, "hello world\n");

				auto FoldedYaml = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: >\n"
						"  hello\n"
						"  world\n"
					)
				;
				DMibExpect(FoldedYaml["text"].f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_Folded);
				DMibExpect(FoldedYaml.f_ToStringYaml(), ==, "text: >\n  hello world\n");
			};

			DMibTestCategory("Colored")
			{
				NStr::CStr Text =
					"# leading\n"
					"name: test # inline\n"
					"count: 3\n"
					"ratio: 1.5\n"
					"enabled: true\n"
					"missing: null\n"
					"quoted: \"a: b\"\n"
					"block: |\n"
					"  line\n"
					"items:\n"
					"  - &a 1\n"
					"  - *a\n"
				;
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock(Text);

				DMibExpect(Json.f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag_None), ==, Json.f_ToStringYaml());
				DMibExpect(NCommandLine::CAnsiEncodingParse::fs_StripEncoding(Json.f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag_AllFeatures)), ==, Json.f_ToStringYaml());
				DMibExpect(Json.f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag_AllFeatures), !=, Json.f_ToStringYaml());

				auto Flow = CJsonWithoutMeta::fs_FromStringYamlFlow("{a: 1, b: [2, true, null], c: text}");
				DMibExpect(Flow.f_ToStringColoredYamlFlow(NCommandLine::EAnsiEncodingFlag_None), ==, Flow.f_ToStringYamlFlow());
				DMibExpect(NCommandLine::CAnsiEncodingParse::fs_StripEncoding(Flow.f_ToStringColoredYamlFlow(NCommandLine::EAnsiEncodingFlag_AllFeatures)), ==, Flow.f_ToStringYamlFlow());

				auto ExtendedJson = CEJsonWithMeta::fs_FromStringYamlFlow("{data: !!binary aGVsbG8=, custom: !Thing {x: 1}}");
				DMibExpect(ExtendedJson.f_ToStringColoredYamlFlow(NCommandLine::EAnsiEncodingFlag_None), ==, ExtendedJson.f_ToStringYamlFlow());
				DMibExpect
					(
						NCommandLine::CAnsiEncodingParse::fs_StripEncoding(ExtendedJson.f_ToStringColoredYamlFlow(NCommandLine::EAnsiEncodingFlag_AllFeatures))
						, ==
						, ExtendedJson.f_ToStringYamlFlow()
					)
				;
			};

			DMibTestCategory("ScalarStyles")
			{
				auto SingleQuoted = CJsonWithMeta::fs_FromStringYamlFlow("'it''s'");
				DMibExpect(SingleQuoted.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_SingleQuoted);
				DMibExpect(SingleQuoted.f_ToStringYamlFlow(), ==, "'it''s'");
				auto DoubleQuoted = CJsonWithMeta::fs_FromStringYamlFlow("\"hello\"");
				DMibExpect(DoubleQuoted.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_DoubleQuoted);
				DMibExpect(DoubleQuoted.f_ToStringYamlFlow(), ==, "\"hello\"");
			};

			DMibTestCategory("BlockComments")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"scalar: 1 # value\n"
						"nested: # key\n"
						"  x: 2\n"
					)
				;
				DMibExpect(Json["scalar"].f_Yaml().f_LineComment(), ==, " # value");
				auto iNested = Json.f_Object().f_OrderedIterator();
				if constexpr (tf_bOrdered)
					++iNested;
				DMibExpect(iNested->f_KeyYaml().f_LineComment(), ==, " # key");
				if constexpr (tf_bOrdered)
					DMibExpect(Json.f_ToStringYaml(), ==, "scalar: 1 # value\nnested: # key\n  x: 2\n");
				else
					DMibExpect(Json.f_ToStringYaml(), ==, "nested: # key\n  x: 2\nscalar: 1 # value\n");

				auto Leading = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"# scalar key\n"
						"scalar: 1\n"
						"items:\n"
						"  # first item\n"
						"  - a\n"
					)
				;
				DMibExpect(Leading.f_Yaml().f_LeadingComment(), ==, "# scalar key\n");
				DMibExpect(Leading["items"].f_Array()[0].f_Yaml().f_LeadingComment(), ==, "  # first item\n");
				if constexpr (tf_bOrdered)
					DMibExpect(Leading.f_ToStringYaml(), ==, "# scalar key\nscalar: 1\nitems:\n  # first item\n  - a\n");
				else
					DMibExpect(Leading.f_ToStringYaml(), ==, "# scalar key\nitems:\n  # first item\n  - a\nscalar: 1\n");
			};

			DMibTestCategory("Tags")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!str true").f_String(), ==, "true");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0xff").f_Integer(), ==, 255);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!bool false").f_Boolean(), ==, false);

				auto Tagged = CJsonWithMeta::fs_FromStringYamlFlow("!!str true");
				DMibExpect(Tagged.f_Yaml().f_TagHandle(), ==, "!!");
				DMibExpect(Tagged.f_Yaml().f_TagSuffix(), ==, "str");
				DMibExpect(Tagged.f_ToStringYamlFlow(), ==, "!!str true");
			};

			DMibTestCategory("EJsonTags")
			{
				auto Binary = CEJsonWithMeta::fs_FromStringYamlFlow("!!binary AAECAw==");
				DMibExpect(Binary.f_IsBinary(), ==, true);
				DMibExpect(Binary.f_Binary().f_GetLen(), ==, 4);
				DMibExpect(Binary.f_Binary()[0], ==, 0);
				DMibExpect(Binary.f_Binary()[3], ==, 3);
				DMibExpect(Binary.f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(Binary.f_ToStringYamlFlow(), ==, "!!binary AAECAw==");
				auto BlockBinary = CEJsonWithMeta::fs_FromStringYamlBlock
					(
						"data: !!binary |\n"
						"  AAEC\n"
						"  Aw==\n"
					)
				;
				DMibExpect(BlockBinary["data"].f_IsBinary(), ==, true);
				DMibExpect(BlockBinary["data"].f_Binary().f_GetLen(), ==, 4);

				auto Timestamp = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00Z");
				DMibExpect(Timestamp.f_IsDate(), ==, true);
				DMibExpect(fg_FormatYamlTimestamp(Timestamp.f_Date()), ==, "2024-01-15T12:00:00Z");
				DMibExpect(Timestamp.f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(Timestamp.f_ToStringYamlFlow(), ==, "!!timestamp 2024-01-15T12:00:00Z");

				auto TimestampOffset = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15 14:30:00 +02:30");
				DMibExpect(fg_FormatYamlTimestamp(TimestampOffset.f_Date()), ==, "2024-01-15T12:00:00Z");

				CEJsonWithMeta GeneratedDate;
				GeneratedDate.f_Date() = NTime::CTimeConvert::fs_CreateTime(2024, 1, 15, 12, 0, 0);
				DMibExpect(GeneratedDate.f_ToStringYamlFlow(), ==, "!!timestamp 2024-01-15T12:00:00Z");
				CEJsonWithMeta InvalidDate(EEJsonType_Date);
				DMibExpect(InvalidDate.f_ToStringYamlFlow(), ==, "!!timestamp null");

				auto UserType = CEJsonWithMeta::fs_FromStringYamlFlow("!Thing {x: 1}");
				DMibExpect(UserType.f_IsUserType(), ==, true);
				DMibExpect(UserType.f_UserType().m_Type, ==, "Thing");
				DMibExpect(UserType.f_UserType().m_Value["x"].f_Integer(), ==, 1);
				DMibExpect(UserType.f_ToStringYamlFlow(), ==, "!Thing {x: 1}");
				auto UserTypePayloadMetadata = CEJsonWithMeta::fs_FromStringYamlFlow("!Thing {x: 'a'}");
				DMibExpect(UserTypePayloadMetadata.f_UserType().m_Value["x"].f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_SingleQuoted);

				auto NamedUserType = CEJsonWithMeta::fs_FromStringYamlFlow
					(
						"%TAG !e! tag:example.com,2026:\n"
						"--- !e!Thing {x: 1}"
					)
				;
				DMibExpect(NamedUserType.f_IsUserType(), ==, true);
				DMibExpect(NamedUserType.f_UserType().m_Type, ==, "tag:example.com,2026:Thing");
				DMibExpect(NamedUserType.f_Yaml().f_TagHandle(), ==, "!e!");
				DMibExpect(NamedUserType.f_Yaml().f_TagSuffix(), ==, "Thing");
				DMibExpect(NamedUserType.f_Yaml().f_DocumentTagHandles()["!e!"], ==, "tag:example.com,2026:");
				DMibExpect(NamedUserType.f_ToStringYamlFlow(), ==, "%TAG !e! tag:example.com,2026:\n---\n!e!Thing {x: 1}");

				auto WrappedDate = CEJsonWithMeta::fs_FromStringYamlFlow("{$date: 477139811000}");
				DMibExpect(WrappedDate.f_IsObject(), ==, true);
				DMibExpect(WrappedDate["$date"].f_Integer(), ==, 477139811000);
				auto WrappedBinary = CEJsonWithMeta::fs_FromStringYamlFlow("{$binary: \"AAECAw==\"}");
				DMibExpect(WrappedBinary.f_IsObject(), ==, true);
				DMibExpect(WrappedBinary["$binary"].f_String(), ==, "AAECAw==");
				auto WrappedUserType = CEJsonWithMeta::fs_FromStringYamlFlow("{$type: \"Thing\", $value: {x: 1}}");
				DMibExpect(WrappedUserType.f_IsObject(), ==, true);
				DMibExpect(WrappedUserType["$type"].f_String(), ==, "Thing");
				DMibExpect(WrappedUserType["$value"]["x"].f_Integer(), ==, 1);

				CEJsonWithMeta ProgrammaticUserType;
				auto &ProgrammaticUserTypeValue = ProgrammaticUserType.f_UserType();
				ProgrammaticUserTypeValue.m_Type = "Thing";
				CEJsonWithMeta ProgrammaticPayload;
				ProgrammaticPayload["literal"]["$date"] = 477139811000;
				fg_SetYamlUserTypeValue(ProgrammaticUserTypeValue, ProgrammaticPayload);
				DMibExpect(ProgrammaticUserTypeValue.m_Value["literal"]["$escape"]["$date"].f_Integer(), ==, 477139811000);
				DMibExpect(fg_GetYamlUserTypeValue(ProgrammaticUserTypeValue), ==, ProgrammaticPayload);
				DMibExpect(ProgrammaticUserType.f_ToStringYamlFlow(), ==, "!Thing {literal: {$escape: {$date: 477139811000}}}");
			};

			DMibTestCategory("YamlFlowTagsProjectToJsonAndEJson")
			{
				auto JsonTimestamp = CJsonWithoutMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00Z");
				DMibExpect(JsonTimestamp.f_IsString(), ==, true);
				DMibExpect(JsonTimestamp.f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonTimestamp.f_ToStringYamlFlow(), ==, "2024-01-15T12:00:00Z");

				auto JsonTimestampMeta = CJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00Z");
				DMibExpect(JsonTimestampMeta.f_IsString(), ==, true);
				DMibExpect(JsonTimestampMeta.f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonTimestampMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(JsonTimestampMeta.f_ToStringYamlFlow(), ==, "!!timestamp 2024-01-15T12:00:00Z");

				auto ExtendedJsonTimestamp = CEJsonWithoutMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00Z");
				DMibExpect(ExtendedJsonTimestamp.f_IsDate(), ==, true);
				DMibExpect(fg_FormatYamlTimestamp(ExtendedJsonTimestamp.f_Date()), ==, "2024-01-15T12:00:00Z");
				DMibExpect(ExtendedJsonTimestamp.f_ToStringYamlFlow(), ==, "!!timestamp 2024-01-15T12:00:00Z");

				auto ExtendedJsonTimestampMeta = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00Z");
				DMibExpect(ExtendedJsonTimestampMeta.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonTimestampMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(ExtendedJsonTimestampMeta.f_ToStringYamlFlow(), ==, "!!timestamp 2024-01-15T12:00:00Z");

				auto JsonInvalidTimestamp = CJsonWithoutMeta::fs_FromStringYamlFlow("!!timestamp null");
				DMibExpect(JsonInvalidTimestamp.f_String(), ==, "null");
				auto JsonInvalidTimestampMeta = CJsonWithMeta::fs_FromStringYamlFlow("!!timestamp null");
				DMibExpect(JsonInvalidTimestampMeta.f_String(), ==, "null");
				DMibExpect(JsonInvalidTimestampMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");
				auto ExtendedJsonInvalidTimestamp = CEJsonWithoutMeta::fs_FromStringYamlFlow("!!timestamp null");
				DMibExpect(ExtendedJsonInvalidTimestamp.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonInvalidTimestamp.f_Date().f_IsValid(), ==, false);
				auto ExtendedJsonInvalidTimestampMeta = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp null");
				DMibExpect(ExtendedJsonInvalidTimestampMeta.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonInvalidTimestampMeta.f_Date().f_IsValid(), ==, false);
				DMibExpect(ExtendedJsonInvalidTimestampMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");

				auto JsonBinary = CJsonWithoutMeta::fs_FromStringYamlFlow("!!binary AAECAw==");
				DMibExpect(JsonBinary.f_IsString(), ==, true);
				DMibExpect(JsonBinary.f_String(), ==, "AAECAw==");
				DMibExpect(JsonBinary.f_ToStringYamlFlow(), ==, "AAECAw==");

				auto JsonBinaryMeta = CJsonWithMeta::fs_FromStringYamlFlow("!!binary AAECAw==");
				DMibExpect(JsonBinaryMeta.f_IsString(), ==, true);
				DMibExpect(JsonBinaryMeta.f_String(), ==, "AAECAw==");
				DMibExpect(JsonBinaryMeta.f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(JsonBinaryMeta.f_ToStringYamlFlow(), ==, "!!binary AAECAw==");

				auto ExtendedJsonBinary = CEJsonWithoutMeta::fs_FromStringYamlFlow("!!binary AAECAw==");
				DMibExpect(ExtendedJsonBinary.f_IsBinary(), ==, true);
				DMibExpect(ExtendedJsonBinary.f_Binary().f_GetLen(), ==, 4);
				DMibExpect(ExtendedJsonBinary.f_ToStringYamlFlow(), ==, "!!binary AAECAw==");

				auto ExtendedJsonBinaryMeta = CEJsonWithMeta::fs_FromStringYamlFlow("!!binary AAECAw==");
				DMibExpect(ExtendedJsonBinaryMeta.f_IsBinary(), ==, true);
				DMibExpect(ExtendedJsonBinaryMeta.f_Binary().f_GetLen(), ==, 4);
				DMibExpect(ExtendedJsonBinaryMeta.f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(ExtendedJsonBinaryMeta.f_ToStringYamlFlow(), ==, "!!binary AAECAw==");

				auto pFlowUserText = "!Outer {x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}, bin: !!binary AAECAw==, literal: {$date: 5}}";
				auto JsonUser = CJsonWithoutMeta::fs_FromStringYamlFlow(pFlowUserText);
				DMibExpect(JsonUser.f_IsObject(), ==, true);
				DMibExpect(JsonUser["x"].f_IsObject(), ==, true);
				DMibExpect(JsonUser["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonUser["bin"].f_String(), ==, "AAECAw==");
				DMibExpect(JsonUser["literal"]["$date"].f_Integer(), ==, 5);
				if constexpr (tf_bOrdered)
					DMibExpect(JsonUser.f_ToStringYamlFlow(), ==, "{x: {y: 2024-01-15T12:00:00Z}, bin: AAECAw==, literal: {$date: 5}}");
				else
					DMibExpect(JsonUser.f_ToStringYamlFlow(), ==, "{bin: AAECAw==, literal: {$date: 5}, x: {y: 2024-01-15T12:00:00Z}}");

				auto JsonUserMeta = CJsonWithMeta::fs_FromStringYamlFlow(pFlowUserText);
				DMibExpect(JsonUserMeta.f_IsObject(), ==, true);
				DMibExpect(JsonUserMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(JsonUserMeta["x"].f_Yaml().f_TagSuffix(), ==, "Inner");
				DMibExpect(JsonUserMeta["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonUserMeta["x"]["y"].f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(JsonUserMeta["bin"].f_String(), ==, "AAECAw==");
				DMibExpect(JsonUserMeta["bin"].f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(JsonUserMeta["literal"]["$date"].f_Integer(), ==, 5);
				if constexpr (tf_bOrdered)
					DMibExpect(JsonUserMeta.f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}, bin: !!binary AAECAw==, literal: {$date: 5}}");
				else
					DMibExpect(JsonUserMeta.f_ToStringYamlFlow(), ==, "!Outer {bin: !!binary AAECAw==, literal: {$date: 5}, x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}}");
				if constexpr (tf_bOrdered)
					DMibExpect(JsonUserMeta.f_ToStringYamlFlow(), ==, pFlowUserText);

				auto ExtendedJsonUser = CEJsonWithoutMeta::fs_FromStringYamlFlow(pFlowUserText);
				DMibExpect(ExtendedJsonUser.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUser.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUser.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUser.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUser.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUser.f_UserType().m_Value["literal"]["$date"].f_Integer(), ==, 5);
				if constexpr (tf_bOrdered)
				{
					DMibExpect
						(
							ExtendedJsonUser.f_ToStringYamlFlow()
							, ==
							, "!Outer {x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}, bin: !!binary AAECAw==, literal: !!timestamp 1970-01-01T00:00:00.005Z}"
						)
					;
				}
				else
				{
					DMibExpect
						(
							ExtendedJsonUser.f_ToStringYamlFlow()
							, ==
							, "!Outer {bin: !!binary AAECAw==, literal: !!timestamp 1970-01-01T00:00:00.005Z, x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}}"
						)
					;
				}

				auto ExtendedJsonUserMeta = CEJsonWithMeta::fs_FromStringYamlFlow(pFlowUserText);
				DMibExpect(ExtendedJsonUserMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["literal"]["$date"].f_Integer(), ==, 5);
				if constexpr (tf_bOrdered)
					DMibExpect(ExtendedJsonUserMeta.f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}, bin: !!binary AAECAw==, literal: {$date: 5}}");
				else
					DMibExpect(ExtendedJsonUserMeta.f_ToStringYamlFlow(), ==, "!Outer {bin: !!binary AAECAw==, literal: {$date: 5}, x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}}");
				if constexpr (tf_bOrdered)
					DMibExpect(ExtendedJsonUserMeta.f_ToStringYamlFlow(), ==, pFlowUserText);
			};

			DMibTestCategory("YamlBlockTagsProjectToJsonAndEJson")
			{
				auto JsonTimestampBlock = CJsonWithoutMeta::fs_FromStringYamlBlock("!!timestamp 2024-01-15T12:00:00Z\n");
				DMibExpect(JsonTimestampBlock.f_IsString(), ==, true);
				DMibExpect(JsonTimestampBlock.f_String(), ==, "2024-01-15T12:00:00Z");
				auto JsonTimestampBlockMeta = CJsonWithMeta::fs_FromStringYamlBlock("!!timestamp 2024-01-15T12:00:00Z\n");
				DMibExpect(JsonTimestampBlockMeta.f_IsString(), ==, true);
				DMibExpect(JsonTimestampBlockMeta.f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonTimestampBlockMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");
				auto ExtendedJsonTimestampBlock = CEJsonWithoutMeta::fs_FromStringYamlBlock("!!timestamp 2024-01-15T12:00:00Z\n");
				DMibExpect(ExtendedJsonTimestampBlock.f_IsDate(), ==, true);
				DMibExpect(fg_FormatYamlTimestamp(ExtendedJsonTimestampBlock.f_Date()), ==, "2024-01-15T12:00:00Z");
				auto ExtendedJsonTimestampBlockMeta = CEJsonWithMeta::fs_FromStringYamlBlock("!!timestamp 2024-01-15T12:00:00Z\n");
				DMibExpect(ExtendedJsonTimestampBlockMeta.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonTimestampBlockMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");

				auto JsonInvalidTimestampBlock = CJsonWithoutMeta::fs_FromStringYamlBlock("!!timestamp null\n");
				DMibExpect(JsonInvalidTimestampBlock.f_String(), ==, "null");
				auto JsonInvalidTimestampBlockMeta = CJsonWithMeta::fs_FromStringYamlBlock("!!timestamp null\n");
				DMibExpect(JsonInvalidTimestampBlockMeta.f_String(), ==, "null");
				DMibExpect(JsonInvalidTimestampBlockMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");
				auto ExtendedJsonInvalidTimestampBlock = CEJsonWithoutMeta::fs_FromStringYamlBlock("!!timestamp null\n");
				DMibExpect(ExtendedJsonInvalidTimestampBlock.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonInvalidTimestampBlock.f_Date().f_IsValid(), ==, false);
				auto ExtendedJsonInvalidTimestampBlockMeta = CEJsonWithMeta::fs_FromStringYamlBlock("!!timestamp null\n");
				DMibExpect(ExtendedJsonInvalidTimestampBlockMeta.f_IsDate(), ==, true);
				DMibExpect(ExtendedJsonInvalidTimestampBlockMeta.f_Date().f_IsValid(), ==, false);
				DMibExpect(ExtendedJsonInvalidTimestampBlockMeta.f_Yaml().f_TagSuffix(), ==, "timestamp");

				auto JsonBinaryBlock = CJsonWithoutMeta::fs_FromStringYamlBlock("!!binary |\n  AAEC\n  Aw==\n");
				DMibExpect(JsonBinaryBlock.f_IsString(), ==, true);
				DMibExpect(JsonBinaryBlock.f_String(), ==, "AAEC\nAw==\n");
				auto JsonBinaryBlockMeta = CJsonWithMeta::fs_FromStringYamlBlock("!!binary |\n  AAEC\n  Aw==\n");
				DMibExpect(JsonBinaryBlockMeta.f_IsString(), ==, true);
				DMibExpect(JsonBinaryBlockMeta.f_String(), ==, "AAEC\nAw==\n");
				DMibExpect(JsonBinaryBlockMeta.f_Yaml().f_TagSuffix(), ==, "binary");
				auto ExtendedJsonBinaryBlock = CEJsonWithoutMeta::fs_FromStringYamlBlock("!!binary |\n  AAEC\n  Aw==\n");
				DMibExpect(ExtendedJsonBinaryBlock.f_IsBinary(), ==, true);
				DMibExpect(ExtendedJsonBinaryBlock.f_Binary().f_GetLen(), ==, 4);
				auto ExtendedJsonBinaryBlockMeta = CEJsonWithMeta::fs_FromStringYamlBlock("!!binary |\n  AAEC\n  Aw==\n");
				DMibExpect(ExtendedJsonBinaryBlockMeta.f_IsBinary(), ==, true);
				DMibExpect(ExtendedJsonBinaryBlockMeta.f_Binary().f_GetLen(), ==, 4);
				DMibExpect(ExtendedJsonBinaryBlockMeta.f_Yaml().f_TagSuffix(), ==, "binary");

				auto pBlockUserText =
					"!Outer\n"
					"  bin: !!binary AAECAw==\n"
					"  literal:\n"
					"    $date: 5\n"
					"  x: !Inner\n"
					"    y: !!timestamp 2024-01-15T12:00:00Z\n"
				;

				auto JsonUserBlock = CJsonWithoutMeta::fs_FromStringYamlBlock(pBlockUserText);
				DMibExpect(JsonUserBlock.f_IsObject(), ==, true);
				DMibExpect(JsonUserBlock["x"].f_IsObject(), ==, true);
				DMibExpect(JsonUserBlock["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonUserBlock["bin"].f_String(), ==, "AAECAw==");
				DMibExpect(JsonUserBlock["literal"]["$date"].f_Integer(), ==, 5);

				auto JsonUserBlockMeta = CJsonWithMeta::fs_FromStringYamlBlock(pBlockUserText);
				DMibExpect(JsonUserBlockMeta.f_IsObject(), ==, true);
				DMibExpect(JsonUserBlockMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(JsonUserBlockMeta["x"].f_Yaml().f_TagSuffix(), ==, "Inner");
				DMibExpect(JsonUserBlockMeta["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonUserBlockMeta["x"]["y"].f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(JsonUserBlockMeta["bin"].f_String(), ==, "AAECAw==");
				DMibExpect(JsonUserBlockMeta["bin"].f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(JsonUserBlockMeta["literal"]["$date"].f_Integer(), ==, 5);
				DMibExpect(JsonUserBlockMeta.f_ToStringYaml(), ==, pBlockUserText);

				auto ExtendedJsonUserBlock = CEJsonWithoutMeta::fs_FromStringYamlBlock(pBlockUserText);
				DMibExpect(ExtendedJsonUserBlock.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Value["literal"]["$date"].f_Integer(), ==, 5);

				auto ExtendedJsonUserBlockMeta = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserText);
				DMibExpect(ExtendedJsonUserBlockMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["literal"]["$date"].f_Integer(), ==, 5);
				DMibExpect(ExtendedJsonUserBlockMeta.f_ToStringYaml(), ==, pBlockUserText);
				DMibExpect(CEJsonWithMeta::fs_FromJson(ExtendedJsonUserBlockMeta.f_ToJson()).f_ToStringYaml(), ==, pBlockUserText);

				auto pBlockUserSeparateTagText =
					"!Outer\n"
					"  bin: !!binary AAECAw==\n"
					"  literal:\n"
					"    $date: 5\n"
					"  x:\n"
					"    !Inner\n"
					"      y: !!timestamp 2024-01-15T12:00:00Z\n"
				;

				auto JsonUserBlockSeparateTagMeta = CJsonWithMeta::fs_FromStringYamlBlock(pBlockUserSeparateTagText);
				DMibExpect(JsonUserBlockSeparateTagMeta.f_IsObject(), ==, true);
				DMibExpect(JsonUserBlockSeparateTagMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(JsonUserBlockSeparateTagMeta["x"].f_IsObject(), ==, true);
				DMibExpect(JsonUserBlockSeparateTagMeta["x"].f_Yaml().f_TagSuffix(), ==, "Inner");
				DMibExpect(JsonUserBlockSeparateTagMeta["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonUserBlockSeparateTagMeta["x"]["y"].f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(JsonUserBlockSeparateTagMeta.f_ToStringYaml(), ==, pBlockUserSeparateTagText);
				CJsonWithMeta JsonUserBlockSeparateTagMetaCopy = JsonUserBlockSeparateTagMeta;
				DMibExpect(JsonUserBlockSeparateTagMetaCopy.f_ToStringYaml(), ==, pBlockUserSeparateTagText);

				auto ExtendedJsonUserBlockSeparateTagMeta = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserSeparateTagText);
				DMibExpect(ExtendedJsonUserBlockSeparateTagMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlockSeparateTagMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockSeparateTagMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserBlockSeparateTagMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserBlockSeparateTagMeta.f_ToStringYaml(), ==, pBlockUserSeparateTagText);
				DMibExpect(CEJsonWithMeta::fs_FromJson(ExtendedJsonUserBlockSeparateTagMeta.f_ToJson()).f_ToStringYaml(), ==, pBlockUserSeparateTagText);

				auto pBlockUserCommentText =
					"# outer leading\n"
					"!Outer\n"
					"  # bin leading\n"
					"  bin: !!binary AAECAw== # bin line\n"
					"  # literal leading\n"
					"  literal: # literal key\n"
					"    # date leading\n"
					"    $date: 5 # date line\n"
					"  # x leading\n"
					"  x: !Inner # x line\n"
					"    # y leading\n"
					"    y: !!timestamp 2024-01-15T12:00:00Z # y line\n"
					"# outer trailing\n"
				;

				auto JsonUserBlockCommentMeta = CJsonWithMeta::fs_FromStringYamlBlock(pBlockUserCommentText);
				DMibExpect(JsonUserBlockCommentMeta.f_Yaml().f_LeadingComment(), ==, "# outer leading\n");
				DMibExpect(JsonUserBlockCommentMeta["bin"].f_Yaml().f_LeadingComment(), ==, "  # bin leading\n");
				DMibExpect(JsonUserBlockCommentMeta["bin"].f_Yaml().f_LineComment(), ==, " # bin line");
				DMibExpect(JsonUserBlockCommentMeta["literal"].f_Yaml().f_LeadingComment(), ==, "  # literal leading\n");
				DMibExpect(JsonUserBlockCommentMeta["literal"]["$date"].f_Yaml().f_LeadingComment(), ==, "    # date leading\n");
				DMibExpect(JsonUserBlockCommentMeta["literal"]["$date"].f_Yaml().f_LineComment(), ==, " # date line");
				DMibExpect(JsonUserBlockCommentMeta["x"].f_Yaml().f_LeadingComment(), ==, "  # x leading\n");
				DMibExpect(JsonUserBlockCommentMeta["x"].f_Yaml().f_LineComment(), ==, " # x line");
				DMibExpect(JsonUserBlockCommentMeta["x"]["y"].f_Yaml().f_LeadingComment(), ==, "    # y leading\n");
				DMibExpect(JsonUserBlockCommentMeta["x"]["y"].f_Yaml().f_LineComment(), ==, " # y line");
				DMibExpect(JsonUserBlockCommentMeta.f_ToStringYaml(), ==, pBlockUserCommentText);
				CJsonWithMeta JsonUserBlockCommentMetaCopy = JsonUserBlockCommentMeta;
				DMibExpect(JsonUserBlockCommentMetaCopy.f_ToStringYaml(), ==, pBlockUserCommentText);

				auto ExtendedJsonUserBlockCommentMeta = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserCommentText);
				DMibExpect(ExtendedJsonUserBlockCommentMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlockCommentMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockCommentMeta.f_ToStringYaml(), ==, pBlockUserCommentText);
				DMibExpect(CEJsonWithMeta::fs_FromJson(ExtendedJsonUserBlockCommentMeta.f_ToJson()).f_ToStringYaml(), ==, pBlockUserCommentText);

				auto pBlockUserSeparateTagCommentText =
					"# outer leading\n"
					"!Outer\n"
					"  # bin leading\n"
					"  bin: !!binary AAECAw== # bin line\n"
					"  # literal leading\n"
					"  literal: # literal key\n"
					"    # date leading\n"
					"    $date: 5 # date line\n"
					"  # x leading\n"
					"  x: # x key\n"
					"    !Inner # x line\n"
					"      # y leading\n"
					"      y: !!timestamp 2024-01-15T12:00:00Z # y line\n"
					"# outer trailing\n"
				;

				auto JsonUserBlockSeparateTagCommentMeta = CJsonWithMeta::fs_FromStringYamlBlock(pBlockUserSeparateTagCommentText);
				DMibExpect(JsonUserBlockSeparateTagCommentMeta.f_Yaml().f_LeadingComment(), ==, "# outer leading\n");
				DMibExpect(JsonUserBlockSeparateTagCommentMeta["x"].f_Yaml().f_LeadingComment(), ==, "  # x leading\n");
				DMibExpect(JsonUserBlockSeparateTagCommentMeta["x"].f_Yaml().f_LineComment(), ==, " # x line");
				DMibExpect(JsonUserBlockSeparateTagCommentMeta["x"]["y"].f_Yaml().f_LeadingComment(), ==, "      # y leading\n");
				DMibExpect(JsonUserBlockSeparateTagCommentMeta["x"]["y"].f_Yaml().f_LineComment(), ==, " # y line");
				DMibExpect(JsonUserBlockSeparateTagCommentMeta.f_ToStringYaml(), ==, pBlockUserSeparateTagCommentText);
				CJsonWithMeta JsonUserBlockSeparateTagCommentMetaCopy = JsonUserBlockSeparateTagCommentMeta;
				DMibExpect(JsonUserBlockSeparateTagCommentMetaCopy.f_ToStringYaml(), ==, pBlockUserSeparateTagCommentText);

				auto ExtendedJsonUserBlockSeparateTagCommentMeta = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserSeparateTagCommentText);
				DMibExpect(ExtendedJsonUserBlockSeparateTagCommentMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlockSeparateTagCommentMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockSeparateTagCommentMeta.f_ToStringYaml(), ==, pBlockUserSeparateTagCommentText);
				DMibExpect(CEJsonWithMeta::fs_FromJson(ExtendedJsonUserBlockSeparateTagCommentMeta.f_ToJson()).f_ToStringYaml(), ==, pBlockUserSeparateTagCommentText);

				auto pBlockUserCommentWhitespaceText =
					"                                            # outer leading\n"
					"!Outer\n"
					"                                            # bin leading\n"
					"  bin: !!binary AAECAw==                    # bin line\n"
					"                                            # literal leading\n"
					"\n"
					"  literal:                                  # literal key\n"
					"                                            # date leading\n"
					"    $date: 5                                # date line\n"
					"                                            # x leading\n"
					"  x: !Inner                                 # x line\n"
					"                                            # y leading\n"
					"    y: !!timestamp 2024-01-15T12:00:00Z     # y line\n"
					"\n"
					"\n"
					"                                            # outer trailing\n"
				;
				auto BlockUserCommentWhitespaceCommentMeta = CJsonWithMeta::fs_FromStringYamlBlock(pBlockUserCommentWhitespaceText);
				DMibExpect(BlockUserCommentWhitespaceCommentMeta.f_ToStringYaml(), ==, pBlockUserCommentWhitespaceText);
				auto BlockUserCommentWhitespaceCommentMetaEJson = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserCommentWhitespaceText);
				DMibExpect(BlockUserCommentWhitespaceCommentMetaEJson.f_ToStringYaml(), ==, pBlockUserCommentWhitespaceText);
				auto BlockUserCommentWhitespaceCommentNoMeta = CJsonWithoutMeta::fs_FromStringYamlBlock(pBlockUserCommentWhitespaceText);
				DMibExpect(BlockUserCommentWhitespaceCommentNoMeta.f_ToStringYaml(), !=, pBlockUserCommentWhitespaceText);
				auto BlockUserCommentWhitespaceCommentNoMetaEJson = CEJsonWithoutMeta::fs_FromStringYamlBlock(pBlockUserCommentWhitespaceText);
				DMibExpect(BlockUserCommentWhitespaceCommentNoMetaEJson.f_ToStringYaml(), !=, pBlockUserCommentWhitespaceText);
			};

			DMibTestCategory("YamlMixedTagsProjectToJsonAndEJson")
			{
				auto pMixedText =
					"!Outer\n"
					"  list: [!!binary AAECAw==, {$date: 5}]\n"
					"  x: !Inner {literal: {$binary: keep}, y: !!timestamp 2024-01-15T12:00:00Z}\n"
				;

				auto JsonMixed = CJsonWithoutMeta::fs_FromStringYaml(pMixedText);
				DMibExpect(JsonMixed.f_IsObject(), ==, true);
				DMibExpect(JsonMixed["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonMixed["x"]["literal"]["$binary"].f_String(), ==, "keep");
				DMibExpect(JsonMixed["list"].f_IsArray(), ==, true);
				DMibExpect(JsonMixed["list"][0].f_String(), ==, "AAECAw==");
				DMibExpect(JsonMixed["list"][1]["$date"].f_Integer(), ==, 5);

				auto JsonMixedMeta = CJsonWithMeta::fs_FromStringYaml(pMixedText);
				DMibExpect(JsonMixedMeta.f_IsObject(), ==, true);
				DMibExpect(JsonMixedMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(JsonMixedMeta["x"].f_Yaml().f_TagSuffix(), ==, "Inner");
				DMibExpect(JsonMixedMeta["x"]["y"].f_String(), ==, "2024-01-15T12:00:00Z");
				DMibExpect(JsonMixedMeta["x"]["y"].f_Yaml().f_TagSuffix(), ==, "timestamp");
				DMibExpect(JsonMixedMeta["x"]["literal"]["$binary"].f_String(), ==, "keep");
				DMibExpect(JsonMixedMeta["list"].f_IsArray(), ==, true);
				DMibExpect(JsonMixedMeta["list"][0].f_String(), ==, "AAECAw==");
				DMibExpect(JsonMixedMeta["list"][0].f_Yaml().f_TagSuffix(), ==, "binary");
				DMibExpect(JsonMixedMeta["list"][1]["$date"].f_Integer(), ==, 5);
				DMibExpect(JsonMixedMeta.f_ToStringYaml(), ==, pMixedText);

				auto ExtendedJsonMixed = CEJsonWithoutMeta::fs_FromStringYaml(pMixedText);
				DMibExpect(ExtendedJsonMixed.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["x"]["$value"]["literal"]["$binary"].f_String(), ==, "keep");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"].f_IsArray(), ==, true);
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"][0]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"][1]["$date"].f_Integer(), ==, 5);

				auto ExtendedJsonMixedMeta = CEJsonWithMeta::fs_FromStringYaml(pMixedText);
				DMibExpect(ExtendedJsonMixedMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonMixedMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$value"]["literal"]["$binary"].f_String(), ==, "keep");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"].f_IsArray(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"][0]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"][1]["$date"].f_Integer(), ==, 5);
				DMibExpect(ExtendedJsonMixedMeta.f_ToStringYaml(), ==, pMixedText);
				DMibExpect(CEJsonWithMeta::fs_FromJson(ExtendedJsonMixedMeta.f_ToJson()).f_ToStringYaml(), ==, pMixedText);
			};

			DMibTestCategory("RegressionScalarEdges")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow(".5").f_Float(), ==, 0.5);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("-.5").f_Float(), ==, -0.5);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("1e+2").f_Float(), ==, 100.0);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("-1e2").f_Float(), ==, -100.0);

				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'---'").f_String(), ==, "---");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'...'").f_String(), ==, "...");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n--- {b: 2}"), fs_MakeParseException("Expected end of input after one YAML document", 2, 1, 11));

				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"a\\\n  b\"").f_String(), ==, "ab");
			};

			DMibTestCategory("RegressionTags")
			{
				auto LocalTaggedScalar = CEJsonWithMeta::fs_FromStringYamlFlow("!Thing 42");
				DMibExpect(LocalTaggedScalar.f_IsUserType(), ==, true);
				DMibExpect(LocalTaggedScalar.f_UserType().m_Type, ==, "Thing");
				DMibExpect(LocalTaggedScalar.f_UserType().m_Value.f_IsInteger(), ==, true);
				DMibExpect(LocalTaggedScalar.f_UserType().m_Value.f_Integer(), ==, 42);

				auto UnknownCoreTaggedScalar = CEJsonWithMeta::fs_FromStringYamlFlow("!!Foo 42");
				DMibExpect(UnknownCoreTaggedScalar.f_IsUserType(), ==, true);
				DMibExpect(UnknownCoreTaggedScalar.f_UserType().m_Value.f_IsInteger(), ==, true);
				DMibExpect(UnknownCoreTaggedScalar.f_UserType().m_Value.f_Integer(), ==, 42);

				auto TaggedMap = CEJsonWithMeta::fs_FromStringYamlBlock("!Thing\n  x: 1\n");
				DMibExpect(TaggedMap.f_IsUserType(), ==, true);
				DMibExpect(TaggedMap.f_UserType().m_Value["x"].f_Integer(), ==, 1);

				auto ExplicitString = CJsonWithMeta::fs_FromStringYamlFlow("!!str \"true\"");
				ExplicitString = "false";
				DMibExpect(ExplicitString.f_Yaml().f_TagSuffix(), ==, "str");
				DMibExpect(ExplicitString.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_DoubleQuoted);

				auto ExplicitBool = CJsonWithMeta::fs_FromStringYamlFlow("!!bool \"true\"");
				ExplicitBool = false;
				DMibExpect(ExplicitBool.f_Yaml().f_TagSuffix(), ==, "bool");
				DMibExpect(ExplicitBool.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_DoubleQuoted);
			};

			DMibTestCategory("RegressionAnchors")
			{
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlBlock
						(
							"value: &v\n"
							"  x: 1\n"
							"copy: !!map *v\n"
						)
						, fs_MakeParseException("YAML alias node must not specify properties", 3, 13, 26)
					)
				;

				auto DuplicateAnchors = CJsonWithMeta::fs_FromStringYamlFlow("[&d {x: 1}, &d {x: 2}, *d]");
				DMibExpect(DuplicateAnchors[2]["x"].f_Integer(), ==, 2);
				DMibExpect(DuplicateAnchors.f_ToStringYamlFlow(), ==, "[&d {x: 1}, &d {x: 2}, {x: 2}]");

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("{self: &a {self: *a}}"), fs_MakeParseException("cyclic alias not supported", 1, 20, 19));
			};

			DMibTestCategory("RegressionCommentsAndBlocks")
			{
				auto CommentedKey = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"parent: # c\n"
						"\n"
						"  child: 1\n"
					)
				;
				DMibExpect(CommentedKey["parent"]["child"].f_Integer(), ==, 1);

				auto DedentedComment = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"items:\n"
						"  - a\n"
						"# after\n"
						"next: b\n"
					)
				;
				DMibExpect(DedentedComment["items"].f_Array()[0].f_String(), ==, "a");
				DMibExpect(DedentedComment["next"].f_String(), ==, "b");

				auto BlockScalar = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: |+2 # header\n"
						"  hi\n"
						"\n"
					)
				;
				DMibExpect(BlockScalar["text"].f_Yaml().f_ChompIndicator(), ==, '+');
				DMibExpect(BlockScalar["text"].f_Yaml().f_BlockIndentHint(), ==, 2);
				DMibExpect(BlockScalar["text"].f_Yaml().f_LineComment(), ==, " # header");

				auto TaggedBlockScalar = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: !Thing |-\n"
						"  hi\n"
					)
				;
				DMibExpect(TaggedBlockScalar.f_ToStringYaml(), ==, "text: !Thing |-\n  hi\n");
			};

			DMibTestCategory("RegressionCompactAndWrappers")
			{
				DMibExpectException(CJsonWithMeta::fs_FromStringYamlBlock("root: a: 1\n  b: 2\n"), fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 1, 8, 7));
				DMibExpectException(CJsonWithMeta::fs_FromStringYamlBlock("root: 'a': 1\n"), fs_MakeParseException("Unexpected character after YAML node", 1, 10, 9));
				DMibExpectException(CJsonWithMeta::fs_FromStringYamlBlock("items: - a\n  - b\n"), fs_MakeParseException("This indicator cannot start a YAML plain scalar", 1, 8, 7));

				auto CommentedSequence = CJsonWithMeta::fs_FromStringYamlBlock("items:\n  - a\n  # keep\n  - b\n");
				DMibExpect(CommentedSequence["items"].f_Array()[1].f_Yaml().f_LeadingComment(), ==, "  # keep\n");
				DMibExpect(CommentedSequence.f_ToStringYaml(), ==, "items:\n  - a\n  # keep\n  - b\n");

				auto EscapedWrapper = CEJsonWithMeta::fs_FromStringYamlFlow("{$escape: {$date: 5}}");
				DMibExpect(EscapedWrapper.f_IsObject(), ==, true);
				DMibExpect(EscapedWrapper["$escape"]["$date"].f_Integer(), ==, 5);
				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("{$date: \"bad\"}")["$date"].f_String(), ==, "bad");
			};

			DMibTestCategory("RegressionPayloadValidation")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int abc"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 9223372036854775808"), fs_MakeParseException("YAML integer out of range", 1, 7, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -9223372036854775809"), fs_MakeParseException("YAML integer out of range", 1, 7, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("9223372036854775808"), fs_MakeParseException("YAML integer out of range", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("-9223372036854775809"), fs_MakeParseException("YAML integer out of range", 1, 1, 0));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("9223372036854775807").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("-9223372036854775808").f_Integer(), ==, TCLimitsInt<int64>::mc_Min);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0x8000000000000000"), fs_MakeParseException("YAML integer out of range", 1, 7, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0x10"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0x7fffffffffffffff").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int +0x10"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0X1F"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0x"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::template fs_FromStringYaml<CYamlOutOfRangeAsFloat>("!!int -0x10000000000000000"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int +5").f_Integer(), ==, 5);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -9223372036854775808").f_Integer(), ==, TCLimitsInt<int64>::mc_Min);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0o1000000000000000000000"), fs_MakeParseException("YAML integer out of range", 1, 7, 6));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0o10"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0o777777777777777777777").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0O17"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!float xyz"), DMibErrorInstance("Invalid YAML !!float scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!bool maybe"), DMibErrorInstance("Invalid YAML !!bool scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!null oops"), DMibErrorInstance("Invalid YAML !!null scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!str {a: 1}"), DMibErrorInstance("YAML scalar tag requires a scalar value"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!float .nan").f_Float().f_IsNan(), ==, true);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!null ").f_IsNull(), ==, true);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!null null").f_IsNull(), ==, true);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!bool FALSE").f_Boolean(), ==, false);
			};

			DMibTestCategory("RegressionDirectives")
			{
				auto WithComment = CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.2 # ok\n--- 1");
				DMibExpect(WithComment.f_Integer(), ==, 1);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.3\n--- 1").f_Integer(), ==, 1);

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%YAML 2.0\n--- 1"), fs_MakeParseException("Unsupported YAML directive", 1, 1, 0));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%TAG !e! tag:example, junk\n--- 1"), fs_MakeParseException("Invalid YAML %TAG directive", 1, 1, 0));
			};

			DMibTestCategory("RegressionVerbatimTag")
			{
				auto Verbatim = CEJsonWithMeta::fs_FromStringYamlFlow("!<tag:foo,2024:Bar> 42");
				DMibExpect(Verbatim.f_IsUserType(), ==, true);
				DMibExpect(Verbatim.f_UserType().m_Type, ==, "tag:foo,2024:Bar");
				DMibExpect(Verbatim.f_Yaml().f_TagResolved(), ==, "tag:foo,2024:Bar");
				DMibExpect(Verbatim.f_ToStringYamlFlow().f_Find("!<tag:foo,2024:Bar>"), >=, 0);
			};

			DMibTestCategory("RegressionDocumentMarkerSeparation")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'---'").f_String(), ==, "---");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'...'").f_String(), ==, "...");
				auto Plain = CJsonWithoutMeta::fs_FromStringYamlFlow("---hello");
				DMibExpect(Plain.f_String(), ==, "---hello");
				auto PlainDots = CJsonWithoutMeta::fs_FromStringYamlFlow("...world");
				DMibExpect(PlainDots.f_String(), ==, "...world");
			};

			DMibTestCategory("RegressionPlainScalarFold")
			{
				auto Folded = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"key: value\n"
						"  continued\n"
					)
				;
				DMibExpect(Folded["key"].f_String(), ==, "value continued");
			};

			DMibTestCategory("RegressionQuotedScalarFold")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"hello\n  world\"").f_String(), ==, "hello world");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'hello\n  world'").f_String(), ==, "hello world");
			};

			DMibTestCategory("RegressionQuotedKeyColon")
			{
				auto Mapping = CJsonWithMeta::fs_FromStringYamlBlock("\"a: b\": value\n");
				DMibExpect(Mapping.f_IsObject(), ==, true);
				DMibExpect(Mapping["a: b"].f_String(), ==, "value");

				auto SingleQuoted = CJsonWithMeta::fs_FromStringYamlBlock("'a: b': value\n");
				DMibExpect(SingleQuoted.f_IsObject(), ==, true);
				DMibExpect(SingleQuoted["a: b"].f_String(), ==, "value");
			};

			DMibTestCategory("RegressionDashPrefixedScalar")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock("name: -value\n");
				DMibExpect(Json["name"].f_IsString(), ==, true);
				DMibExpect(Json["name"].f_String(), ==, "-value");
			};

			DMibTestCategory("RegressionFloatExponents")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("1.5e-3").f_Float(), ==, 0.0015);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("1.5E+10").f_Float(), ==, 1.5e10);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("-1.5e+2").f_Float(), ==, -150.0);
			};

			DMibTestCategory("High Precision Floats")
			{
				auto fCheck = [&](NStr::CStr const &_Case, fp64 _Value, NStr::CStr const &_Expected, NStr::CStr const &_ExpectedDefault)
					{
						DMibTestPath(_Case);

						CJsonWithMeta Json(EJsonType_Object);
						Json["a"] = _Value;

						auto const Flag = EJsonDialectFlag_HighPrecisionFloat;
						NStr::CStr Block = Json.f_ToStringYaml("  ", Flag);
						NStr::CStr Flow = Json.f_ToStringYamlFlow(nullptr, Flag);
						NStr::CStr Colored = NCommandLine::CAnsiEncodingParse::fs_StripEncoding(Json.f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag_AllFeatures, "  ", Flag));

						DMibExpect(Block.f_Trim(), ==, "a: " + _Expected);
						DMibExpect(Colored.f_Trim(), ==, "a: " + _Expected);
						DMibExpect(Json.f_ToStringYaml().f_Trim(), ==, "a: " + _ExpectedDefault);

						CJsonWithMeta JsonScalar(_Value);
						JsonScalar.f_Yaml().f_SetTag("!!", "float", "tag:yaml.org,2002:float");
						JsonScalar.f_Yaml().f_SetScalarStyle(EYamlScalarStyle_Literal);
						DMibExpect(JsonScalar.f_ToStringYaml("  ", Flag).f_Trim(), ==, "!!float |-\n  " + _Expected);

						CEJsonWithMeta ExtendedScalar(_Value);
						ExtendedScalar.f_Yaml().f_SetTag("!!", "float", "tag:yaml.org,2002:float");
						ExtendedScalar.f_Yaml().f_SetScalarStyle(EYamlScalarStyle_Folded);
						DMibExpect(ExtendedScalar.f_ToStringYaml("  ", Flag).f_Trim(), ==, "!!float >-\n  " + _Expected);

						DMibExpect(fg_BitCast<uint64>(CJsonWithoutMeta::fs_FromStringYaml(Block)["a"].f_Float()), ==, fg_BitCast<uint64>(_Value));
						DMibExpect(fg_BitCast<uint64>(CJsonWithoutMeta::fs_FromStringYaml(Flow)["a"].f_Float()), ==, fg_BitCast<uint64>(_Value));
					}
				;

				fCheck("TenthPlusFifth", fp64(0.1) + fp64(0.2), "0.30000000000000004", "0.3");
				fCheck("Third", 1.0 / 3.0, "0.3333333333333333", "0.333333333333333");
				fCheck("SeventeenDigits", -1.2345678901234567, "-1.2345678901234567", "-1.23456789012346");
				fCheck("Whole", 12000.0, "12000.0", "12000.0");
			};

			DMibTestCategory("Default Floats Of Any Magnitude")
			{
				auto fCheck = [&](NStr::CStr const &_Case, fp64 _Value)
					{
						DMibTestPath(_Case);

						CJsonWithMeta Json(EJsonType_Object);
						Json["a"] = _Value;

						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Json.f_ToStringYaml("  "))["a"].f_Float(), ==, _Value);
						DMibExpect(CJsonWithoutMeta::fs_FromStringYaml(Json.f_ToStringYamlFlow(nullptr))["a"].f_Float(), ==, _Value);
					}
				;

				fCheck("Large", 1e200);
				fCheck("NegativeLarge", -1.5e300);
				fCheck("Small", 1e-200);
				fCheck("Digits", 1.23456789012345e-113);
				fCheck("NegativeSmall", -2.5e-307);
			};

			DMibTestCategory("RegressionIntegerStrictness")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock("a: 12abc\n");
				DMibExpect(Json["a"].f_IsString(), ==, true);
				DMibExpect(Json["a"].f_String(), ==, "12abc");
			};

			DMibTestCategory("RegressionSurrogateEscapes")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\uD83D\\uDE00\"").f_String(), ==, "😀");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\uD83D\""), fs_MakeParseException("Missing YAML low surrogate escape", 1, 8, 7));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\uDC00\""), fs_MakeParseException("Unexpected YAML low surrogate escape", 1, 8, 7));
			};

			DMibTestCategory("RegressionTimestampValidation")
			{
				DMibExpectException(CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15 14:30:00 +25:00"), DMibErrorInstance("YAML timestamp timezone hour out of range"));
				DMibExpectException(CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15 14:30:00 +02:75"), DMibErrorInstance("YAML timestamp timezone minute out of range"));

				auto AlmostNextSecond = NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, NTime::NPrivate::CConst::mc_FractionDividend - 1);
				DMibExpect(fg_FormatYamlTimestamp(AlmostNextSecond), ==, "2024-01-15T12:00:59.9999999999999999999Z");

				auto NineDigitFraction = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00.999999999Z");
				DMibExpect(fg_FormatYamlTimestamp(NineDigitFraction.f_Date()), ==, "2024-01-15T12:00:00.999999999Z");

				auto TenDigitFraction = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00.9999999999Z");
				DMibExpect(fg_FormatYamlTimestamp(TenDigitFraction.f_Date()), ==, "2024-01-15T12:00:00.9999999999Z");
			};

			DMibTestCategory("RegressionFoldedMoreIndented")
			{
				auto Folded = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: >\n"
						"  hello\n"
						"    world\n"
						"  end\n"
					)
				;
				DMibExpect(Folded["text"].f_String().f_Find("world"), >=, 0);
				DMibExpect(Folded["text"].f_String().f_Find("\n  world"), >=, 0);
				DMibExpect(Folded["text"].f_String()[Folded["text"].f_String().f_GetLen() - 1], ==, '\n');
			};

			DMibTestCategory("RegressionBlockScalarChomp")
			{
				auto Strip = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: |-\n"
						"  hi\n"
						"  there\n"
					)
				;
				DMibExpect(Strip["text"].f_String(), ==, "hi\nthere");
				DMibExpect(Strip["text"].f_Yaml().f_ChompIndicator(), ==, '-');

				auto Clip = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: |\n"
						"  hi\n"
						"\n"
						"\n"
					)
				;
				DMibExpect(Clip["text"].f_String(), ==, "hi\n");

				auto Keep = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: |+\n"
						"  hi\n"
						"\n"
						"\n"
					)
				;
				DMibExpect(Keep["text"].f_String(), ==, "hi\n\n\n");
				DMibExpect(Keep["text"].f_Yaml().f_ChompIndicator(), ==, '+');
			};

			DMibTestCategory("RegressionComplexKeyDetection")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock("?abc: 1\n");
				DMibExpect(Json.f_IsObject(), ==, true);
				DMibExpect(Json["?abc"].f_Integer(), ==, 1);
			};

			DMibTestCategory("RegressionTaggedDoesNotCollapseWrapper")
			{
				auto pOriginalText = "!Thing {$date: 5}";
				auto Tagged = CEJsonWithMeta::fs_FromStringYamlFlow(pOriginalText);
				DMibExpect(Tagged.f_IsUserType(), ==, true);
				DMibExpect(Tagged.f_UserType().m_Type, ==, "Thing");
				DMibExpect(Tagged.f_IsDate(), ==, false);

				auto Round = Tagged.f_ToStringYamlFlow();
				DMibExpect(Round, ==, pOriginalText);

				auto Reparsed = CEJsonWithMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Tagged, ==, Reparsed);
				DMibExpect(Reparsed.f_IsUserType(), ==, true);
				DMibExpect(Reparsed.f_UserType().m_Type, ==, "Thing");
				DMibExpect(Reparsed.f_ToStringYamlFlow(), ==, Round);

				auto pFlowSequenceText = "!Thing [{$date: 5}]";
				auto FlowSequence = CEJsonWithMeta::fs_FromStringYamlFlow(pFlowSequenceText);
				DMibExpect(FlowSequence.f_IsUserType(), ==, true);
				DMibExpect(FlowSequence.f_UserType().m_Value.f_IsArray(), ==, true);
				DMibExpect(FlowSequence.f_UserType().m_Value[0].f_IsObject(), ==, true);

				auto FlowSequenceRound = FlowSequence.f_ToStringYamlFlow();
				DMibExpect(FlowSequenceRound, ==, pFlowSequenceText);

				if (FlowSequenceRound == pFlowSequenceText)
				{
					auto FlowSequenceReparsed = CEJsonWithMeta::fs_FromStringYaml(FlowSequenceRound);
					DMibExpect(FlowSequence, ==, FlowSequenceReparsed);
					DMibExpect(FlowSequenceReparsed.f_ToStringYamlFlow(), ==, FlowSequenceRound);
				}

				auto pBlockSequenceText =
					"!Thing\n"
					"- {$date: 5}\n"
				;

				auto BlockSequence = CEJsonWithMeta::fs_FromStringYaml(pBlockSequenceText);
				DMibExpect(BlockSequence.f_IsUserType(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value.f_IsArray(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value[0].f_IsObject(), ==, true);

				auto BlockSequenceRound = BlockSequence.f_ToStringYaml();
				DMibExpect(BlockSequenceRound, ==, pBlockSequenceText);

				auto BlockSequenceReparsed = CEJsonWithMeta::fs_FromStringYaml(BlockSequenceRound);
				DMibExpect(BlockSequence, ==, BlockSequenceReparsed);
				DMibExpect(BlockSequenceReparsed.f_ToStringYamlFlow(), ==, "!Thing [{$date: 5}]");
			};

			DMibTestCategory("EscapeRoundtrips")
			{
				auto pOriginalText = "!Thing {$escape: 5}";
				auto Tagged = CEJsonWithMeta::fs_FromStringYamlFlow(pOriginalText);
				auto Round = Tagged.f_ToStringYamlFlow();
				DMibExpect(Round, ==, pOriginalText);
				auto Reparsed = CEJsonWithMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Tagged, ==, Reparsed);
			};

			DMibTestCategory("RegressionTaggedDoesNotCollapseWrapperNoMeta")
			{
				auto pOriginalText = "!Thing {$date: 5}";
				auto Tagged = CEJsonWithoutMeta::fs_FromStringYamlFlow(pOriginalText);
				DMibExpect(Tagged.f_IsUserType(), ==, true);
				DMibExpect(Tagged.f_UserType().m_Type, ==, "Thing");
				DMibExpect(Tagged.f_IsDate(), ==, false);

				auto Round = Tagged.f_ToStringYamlFlow();
				DMibExpect(Round, ==, pOriginalText);

				auto Reparsed = CEJsonWithoutMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Tagged, ==, Reparsed);
				DMibExpect(Reparsed.f_IsUserType(), ==, true);
				DMibExpect(Reparsed.f_UserType().m_Type, ==, "Thing");
				DMibExpect(Reparsed.f_ToStringYamlFlow(), ==, Round);

				auto pFlowSequenceText = "!Thing [{$date: 5}]";
				auto FlowSequence = CEJsonWithoutMeta::fs_FromStringYamlFlow(pFlowSequenceText);
				DMibExpect(FlowSequence.f_IsUserType(), ==, true);
				DMibExpect(FlowSequence.f_UserType().m_Value.f_IsArray(), ==, true);
				DMibExpect(FlowSequence.f_UserType().m_Value[0].f_IsObject(), ==, true);

				auto FlowSequenceRound = FlowSequence.f_ToStringYamlFlow();
				DMibExpect(FlowSequenceRound, ==, "!Thing [!!timestamp 1970-01-01T00:00:00.005Z]");

				auto FlowSequenceReparsed = CEJsonWithoutMeta::fs_FromStringYaml(FlowSequenceRound);
				DMibExpect(FlowSequence, ==, FlowSequenceReparsed);
				DMibExpect(FlowSequenceReparsed.f_ToStringYamlFlow(), ==, FlowSequenceRound);

				auto pBlockSequenceText =
					"!Thing\n"
					"- {$date: 5}\n"
				;

				auto BlockSequence = CEJsonWithoutMeta::fs_FromStringYaml(pBlockSequenceText);
				DMibExpect(BlockSequence.f_IsUserType(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value.f_IsArray(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value[0].f_IsObject(), ==, true);

				auto BlockSequenceRound = BlockSequence.f_ToStringYaml();
				DMibExpect(BlockSequenceRound, ==, "!Thing [!!timestamp 1970-01-01T00:00:00.005Z]\n");

				auto BlockSequenceReparsed = CEJsonWithoutMeta::fs_FromStringYaml(BlockSequenceRound);
				DMibExpect(BlockSequence, ==, BlockSequenceReparsed);
				DMibExpect(BlockSequenceReparsed.f_ToStringYaml(), ==, BlockSequenceRound);

				auto pLiteralTypeText = "!Thing {x: {$escape: {$type: Literal, $value: 5}}}";
				auto LiteralType = CEJsonWithoutMeta::fs_FromStringYamlFlow(pLiteralTypeText);
				auto LiteralTypeRound = LiteralType.f_ToStringYamlFlow();
				DMibExpect(LiteralTypeRound, ==, pLiteralTypeText);
				DMibExpect(LiteralType, ==, CEJsonWithoutMeta::fs_FromStringYamlFlow(LiteralTypeRound));
			};

			DMibTestCategory("EscapeRoundwripsNoMeta")
			{
				auto pOriginalText = "!Thing {$escape: 5}";
				auto Tagged = CEJsonWithoutMeta::fs_FromStringYamlFlow(pOriginalText);
				auto Round = Tagged.f_ToStringYamlFlow();
				DMibExpect(Round, ==, pOriginalText);
				auto Reparsed = CEJsonWithoutMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Tagged, ==, Reparsed);
			};

			DMibTestCategory("RegressionTrailingComment")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"a: 1\n"
						"b: 2\n"
						"# trailing\n"
					)
				;
				DMibExpect
					(
						Json.f_ToStringYaml()
						, ==
						, "a: 1\n"
						"b: 2\n"
						"# trailing\n"
					)
				;

				auto TrailingBeforeBlank = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"a: 1\n"
						"# trailing a\n"
						"\n"
						"b: 2\n"
					)
				;
				DMibExpect(TrailingBeforeBlank["a"].f_Yaml().f_TrailingComment(), ==, "# trailing a\n\n");
				DMibExpect(TrailingBeforeBlank["b"].f_Yaml().f_LeadingComment(), ==, "");
				DMibExpect
					(
						TrailingBeforeBlank.f_ToStringYaml()
						, ==
						, "a: 1\n"
						"# trailing a\n"
						"\n"
						"b: 2\n"
					)
				;

				auto RootScalarWithComments = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"# c\n"
						"1 # x\n"
					)
				;
				DMibExpect
					(
						RootScalarWithComments.f_ToStringYaml()
						, ==
						, "# c\n"
						"1 # x\n"
					)
				;

				auto TrailingBeforeBlankAndLeading = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"a: 1\n"
						"# trailing a\n"
						"\n"
						"# leading b\n"
						"b: 2\n"
					)
				;
				DMibExpect(TrailingBeforeBlankAndLeading["a"].f_Yaml().f_TrailingComment(), ==, "# trailing a\n\n");
				DMibExpect(TrailingBeforeBlankAndLeading["b"].f_Yaml().f_LeadingComment(), ==, "# leading b\n");
				DMibExpect
					(
						TrailingBeforeBlankAndLeading.f_ToStringYaml()
						, ==
						, "a: 1\n"
						"# trailing a\n"
						"\n"
						"# leading b\n"
						"b: 2\n"
					)
				;

				auto TrailingMiddleAndLeading = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"a: 1\n"
						"# trailing a\n"
						"\n"
						"# middle belongs to a\n"
						"\n"
						"# leading b\n"
						"b: 2\n"
					)
				;
				DMibExpect(TrailingMiddleAndLeading["a"].f_Yaml().f_TrailingComment(), ==, "# trailing a\n\n# middle belongs to a\n\n");
				DMibExpect(TrailingMiddleAndLeading["b"].f_Yaml().f_LeadingComment(), ==, "# leading b\n");
				DMibExpect
					(
						TrailingMiddleAndLeading.f_ToStringYaml()
						, ==
						, "a: 1\n"
						"# trailing a\n"
						"\n"
						"# middle belongs to a\n"
						"\n"
						"# leading b\n"
						"b: 2\n"
					)
				;
			};

			DMibTestCategory("RegressionHexEscapes")
			{
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\x41\"").f_String(), ==, "A");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\U0001F600\"").f_String(), ==, "😀");
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\a\\b\\v\\f\"").f_String(), ==, "\a\b\v\f");
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\xZZ\""), fs_MakeParseException("Invalid YAML hex escape", 1, 4, 3));
			};

			DMibTestCategory("RegressionControlEmission")
			{
				CJsonWithMeta Value;
				NStr::CStr Raw;
				Raw += '\x01';
				Raw += "hello";
				Value = Raw;
				auto Emitted = Value.f_ToStringYamlFlow();
				DMibExpect(Emitted.f_Find("\\x01"), >=, 0);

				auto RoundTripped = CJsonWithMeta::fs_FromStringYamlFlow(Emitted);
				DMibExpect(RoundTripped.f_String(), ==, Raw);

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\0\""), fs_MakeParseException("Null characters not supported in this implementation", 1, 3, 2));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\x00\""), fs_MakeParseException("Null characters not supported in this implementation", 1, 6, 5));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\u0000\""), fs_MakeParseException("Null characters not supported in this implementation", 1, 8, 7));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("\"\\U00000000\""), fs_MakeParseException("Null characters not supported in this implementation", 1, 12, 11));

				DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlFlowConvertNullToSpace>("\"\\0\"").f_String(), ==, " ");
				DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlFlowConvertNullToSpace>("\"\\x00\"").f_String(), ==, " ");
				DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlFlowConvertNullToSpace>("\"\\u0000\"").f_String(), ==, " ");
				DMibExpect(CJsonWithoutMeta::template fs_FromStringYaml<CYamlFlowConvertNullToSpace>("\"\\U00000000\"").f_String(), ==, " ");
			};

			DMibTestCategory("RegressionKeyScalarStyle")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock("'42': ok\n");
				auto iEntry = Json.f_Object().f_OrderedIterator();
				DMibAssertTrue(iEntry);
				if (iEntry)
				{
					DMibExpect(iEntry->f_KeyYaml().f_ScalarStyle(), ==, EYamlScalarStyle_SingleQuoted);
					DMibExpect(Json.f_ToStringYaml(), ==, "'42': ok\n");
				}

				auto DoubleKey = CJsonWithMeta::fs_FromStringYamlBlock("\"x\": 1\n");
				auto iDouble = DoubleKey.f_Object().f_OrderedIterator();
				DMibAssertTrue(iDouble);
				if (iDouble)
					DMibExpect(iDouble->f_KeyYaml().f_ScalarStyle(), ==, EYamlScalarStyle_DoubleQuoted);
			};

			DMibTestCategory("RegressionEmptyValueIsNull")
			{
				auto Json = CJsonWithoutMeta::fs_FromStringYamlBlock("key:\n");
				DMibExpect(Json.f_IsObject(), ==, true);
				DMibExpect(Json["key"].f_IsNull(), ==, true);

				auto Tilde = CJsonWithoutMeta::fs_FromStringYamlFlow("~");
				DMibExpect(Tilde.f_IsNull(), ==, true);
			};

			DMibTestCategory("RegressionScalarStyleRoundTrip")
			{
				auto Single = CJsonWithMeta::fs_FromStringYamlFlow("'plain'");
				DMibExpect(Single.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_SingleQuoted);
				DMibExpect(Single.f_ToStringYamlFlow(), ==, "'plain'");

				auto Double = CJsonWithMeta::fs_FromStringYamlFlow("\"plain\"");
				DMibExpect(Double.f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_DoubleQuoted);
				DMibExpect(Double.f_ToStringYamlFlow(), ==, "\"plain\"");

				auto Literal = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"text: |\n"
						"  hi\n"
					)
				;
				DMibExpect(Literal["text"].f_Yaml().f_ScalarStyle(), ==, EYamlScalarStyle_Literal);
				DMibExpect(Literal.f_ToStringYaml().f_Find("|"), >=, 0);
			};

			DMibTestCategory("RegressionAnchorTagOnAlias")
			{
				DMibExpectException
					(
						CJsonWithMeta::fs_FromStringYamlBlock
						(
							"value: &v\n"
							"  x: 1\n"
							"copy: !!map *v\n"
						)
						, fs_MakeParseException("YAML alias node must not specify properties", 3, 13, 26)
					)
				;
			};

			DMibTestCategory("RegressionAnchorOnSeparateLine")
			{
				auto AnchorOnLine = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"defaults: &d\n"
						"  x: 1\n"
						"copy: *d\n"
					)
				;
				DMibExpect(AnchorOnLine["copy"]["x"].f_Integer(), ==, 1);
				DMibExpect(AnchorOnLine["copy"].f_Yaml().f_Alias(), ==, "d");
			};

			DMibTestCategory("MixedBlockMappingWithFlowValue")
			{
				auto FlowMap = CJsonWithMeta::fs_FromStringYaml
					(
						"name: test\n"
						"point: {x: 1, y: 2}\n"
						"enabled: true\n"
					)
				;
				DMibExpect(FlowMap["name"].f_String(), ==, "test");
				DMibExpect(FlowMap["point"].f_IsObject(), ==, true);
				DMibExpect(FlowMap["point"]["x"].f_Integer(), ==, 1);
				DMibExpect(FlowMap["point"]["y"].f_Integer(), ==, 2);
				DMibExpect(FlowMap["point"].f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Flow);
				DMibExpect(FlowMap["enabled"].f_Boolean(), ==, true);
				DMibExpect(FlowMap.f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Block);
				if constexpr (tf_bOrdered)
					DMibExpect(FlowMap.f_ToStringYaml(), ==, "name: test\npoint: {x: 1, y: 2}\nenabled: true\n");
				else
					DMibExpect(FlowMap.f_ToStringYaml(), ==, "enabled: true\nname: test\npoint: {x: 1, y: 2}\n");

				auto FlowArr = CJsonWithMeta::fs_FromStringYaml
					(
						"name: test\n"
						"items: [1, 2, 3]\n"
					)
				;
				DMibExpect(FlowArr["items"].f_IsArray(), ==, true);
				DMibExpect(FlowArr["items"][0].f_Integer(), ==, 1);
				DMibExpect(FlowArr["items"][2].f_Integer(), ==, 3);
				DMibExpect(FlowArr["items"].f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Flow);
				if constexpr (tf_bOrdered)
					DMibExpect(FlowArr.f_ToStringYaml(), ==, "name: test\nitems: [1, 2, 3]\n");
				else
					DMibExpect(FlowArr.f_ToStringYaml(), ==, "items: [1, 2, 3]\nname: test\n");
			};

			DMibTestCategory("MixedBlockSequenceWithFlowElements")
			{
				auto Json = CJsonWithMeta::fs_FromStringYaml
					(
						"- {x: 1, y: 2}\n"
						"- {x: 3, y: 4}\n"
					)
				;
				DMibExpect(Json.f_IsArray(), ==, true);
				DMibExpect(Json[0].f_IsObject(), ==, true);
				DMibExpect(Json[0]["x"].f_Integer(), ==, 1);
				DMibExpect(Json[1]["y"].f_Integer(), ==, 4);
				DMibExpect(Json.f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Block);
				DMibExpect(Json[0].f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Flow);
				DMibExpect(Json.f_ToStringYaml(), ==, "- {x: 1, y: 2}\n- {x: 3, y: 4}\n");

				auto NestedFlowArr = CJsonWithMeta::fs_FromStringYaml
					(
						"- [1, 2]\n"
						"- [3, 4]\n"
					)
				;
				DMibExpect(NestedFlowArr[0].f_IsArray(), ==, true);
				DMibExpect(NestedFlowArr[0][1].f_Integer(), ==, 2);
				DMibExpect(NestedFlowArr[1][0].f_Integer(), ==, 3);
				DMibExpect(NestedFlowArr[0].f_Yaml().f_NodeStyle(), ==, EYamlNodeStyle_Flow);
				DMibExpect(NestedFlowArr.f_ToStringYaml(), ==, "- [1, 2]\n- [3, 4]\n");
			};

			DMibTestCategory("MixedFlowContainingBlockComments")
			{
				auto Json = CJsonWithMeta::fs_FromStringYaml
					(
						"# header\n"
						"point: {x: 1, y: 2} # inline\n"
						"items: [1, 2]\n"
					)
				;
				DMibExpect(Json.f_Yaml().f_LeadingComment(), ==, "# header\n");
				DMibExpect(Json["point"].f_Yaml().f_LineComment(), ==, " # inline");
				if constexpr (tf_bOrdered)
					DMibExpect(Json.f_ToStringYaml(), ==, "# header\npoint: {x: 1, y: 2} # inline\nitems: [1, 2]\n");
				else
					DMibExpect(Json.f_ToStringYaml(), ==, "# header\nitems: [1, 2]\npoint: {x: 1, y: 2} # inline\n");
			};

			DMibTestCategory("FlowRoundTripWithComment")
			{
				auto Object = CJsonWithMeta::fs_FromStringYamlFlow("{a: 1, b: 2}");
				DMibExpect(Object.f_ToStringYamlFlow(), ==, "{a: 1, b: 2}");

				auto Array = CJsonWithMeta::fs_FromStringYamlFlow("[1, 2, 3]");
				DMibExpect(Array.f_ToStringYamlFlow(), ==, "[1, 2, 3]");

				auto Nested = CJsonWithMeta::fs_FromStringYamlFlow("{a: [1, 2], b: {c: 3}}");
				DMibExpect(Nested.f_ToStringYamlFlow(), ==, "{a: [1, 2], b: {c: 3}}");
			};

			DMibTestCategory("DocumentTrailingCommentByteExact")
			{
				auto Mapping = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"a: 1\n"
						"b: 2\n"
						"# trailing\n"
					)
				;
				DMibExpect
					(
						Mapping.f_ToStringYaml()
						, ==
						, "a: 1\n"
						"b: 2\n"
						"# trailing\n"
					)
				;

				auto AfterSequence = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"items:\n"
						"  - one\n"
						"  - two\n"
						"# trailing\n"
					)
				;
				DMibExpect
					(
						AfterSequence.f_ToStringYaml()
						, ==
						, "items:\n"
						"  - one\n"
						"  - two\n"
						"# trailing\n"
					)
				;
			};

			DMibTestCategory("FlowValueOnSeparateLineUnderBlockKey")
			{
				auto Json = CJsonWithMeta::fs_FromStringYaml
					(
						"key:\n"
						"  {a: 1, b: 2}\n"
					)
				;
				DMibExpect(Json["key"]["a"].f_Integer(), ==, 1);
				DMibExpect(Json["key"]["b"].f_Integer(), ==, 2);
			};

			DMibTestCategory("RegressionNestedTagsPlainJson")
			{
				auto NestedSeq = CJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !!seq [1, 2]}");
				DMibExpect(NestedSeq.f_IsObject(), ==, true);
				DMibExpect(NestedSeq.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(NestedSeq["x"].f_IsArray(), ==, true);
				DMibExpect(NestedSeq["x"].f_Yaml().f_TagSuffix(), ==, "seq");

				auto NestedMap = CJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !!map {y: 1}}");
				DMibExpect(NestedMap["x"].f_Yaml().f_TagSuffix(), ==, "map");
				DMibExpect(NestedMap["x"]["y"].f_Integer(), ==, 1);

				auto NestedUser = CJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {y: 1}}");
				DMibExpect(NestedUser.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(NestedUser["x"].f_Yaml().f_TagSuffix(), ==, "Inner");
				DMibExpect(NestedUser["x"]["y"].f_Integer(), ==, 1);
			};

			DMibTestCategory("RegressionNestedTagsEJson")
			{
				auto NestedUser = CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {y: 1}}");
				DMibExpect(NestedUser.f_IsUserType(), ==, true);
				DMibExpect(NestedUser.f_UserType().m_Type, ==, "Outer");
				auto Round = NestedUser.f_ToStringYamlFlow();
				DMibExpect(Round, ==, "!Outer {x: !Inner {y: 1}}");

				auto Reparsed = CEJsonWithMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Reparsed.f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {y: 1}}");

				auto NestedTimestamp = CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !!timestamp 2024-01-15T12:00:00Z}");
				DMibExpect(NestedTimestamp.f_IsUserType(), ==, true);
				auto TsRound = NestedTimestamp.f_ToStringYamlFlow();
				DMibExpect(TsRound, ==, "!Outer {x: !!timestamp 2024-01-15T12:00:00Z}");

				auto NestedBinary = CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !!binary AAECAw==}");
				DMibExpect(NestedBinary.f_IsUserType(), ==, true);
				auto BinRound = NestedBinary.f_ToStringYamlFlow();
				DMibExpect(BinRound.f_Find("!!binary"), >=, 0);

				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {$escape: 1}}").f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {$escape: 1}}");
				DMibExpect
					(
						CEJsonWithMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {$escape: !Inner {$escape: 1}}}").f_ToStringYamlFlow()
						, ==
						, "!Outer {x: !Inner {$escape: {$type: \"Inner\", $value: {$escape: 1}}}}"
					)
				;
			};

			DMibTestCategory("RegressionNestedTagsEJsonNoMeta")
			{
				auto NestedUser = CEJsonWithoutMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {y: 1}}");
				DMibExpect(NestedUser.f_IsUserType(), ==, true);
				DMibExpect(NestedUser.f_UserType().m_Type, ==, "Outer");
				auto Round = NestedUser.f_ToStringYamlFlow();
				DMibExpect(Round, ==, "!Outer {x: !Inner {y: 1}}");

				auto Reparsed = CEJsonWithoutMeta::fs_FromStringYamlFlow(Round);
				DMibExpect(Reparsed.f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {y: 1}}");

				auto NestedTimestamp = CEJsonWithoutMeta::fs_FromStringYamlFlow("!Outer {x: !!timestamp 2024-01-15T12:00:00Z}");
				DMibExpect(NestedTimestamp.f_IsUserType(), ==, true);
				auto TsRound = NestedTimestamp.f_ToStringYamlFlow();
				DMibExpect(TsRound, ==, "!Outer {x: !!timestamp 2024-01-15T12:00:00Z}");

				auto NestedBinary = CEJsonWithoutMeta::fs_FromStringYamlFlow("!Outer {x: !!binary AAECAw==}");
				DMibExpect(NestedBinary.f_IsUserType(), ==, true);
				auto BinRound = NestedBinary.f_ToStringYamlFlow();
				DMibExpect(BinRound, ==, "!Outer {x: !!binary AAECAw==}");

				DMibExpect(CEJsonWithoutMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {$escape: 1}}").f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {$escape: 1}}");
				DMibExpect
					(
						CEJsonWithoutMeta::fs_FromStringYamlFlow("!Outer {x: !Inner {$escape: !Inner {$escape: 1}}}").f_ToStringYamlFlow()
						, ==
						, "!Outer {x: !Inner {$escape: {$type: Inner, $value: {$escape: 1}}}}"
					)
				;
			};

			DMibTestCategory("RegressionTypeValueDoesNotCollapse")
			{
				auto Object = CEJsonWithMeta::fs_FromStringYamlFlow("{$type: \"Thing\", $value: {x: 1, y: 2}}");
				DMibExpect(Object.f_IsObject(), ==, true);
				DMibExpect(Object["$type"].f_String(), ==, "Thing");
				DMibExpect(Object["$value"]["x"].f_Integer(), ==, 1);
				DMibExpect(Object["$value"]["y"].f_Integer(), ==, 2);

				auto Array = CEJsonWithMeta::fs_FromStringYamlFlow("{$type: \"Thing\", $value: [1, 2, 3]}");
				DMibExpect(Array.f_IsObject(), ==, true);
				DMibExpect(Array["$type"].f_String(), ==, "Thing");
				DMibExpect(Array["$value"].f_IsArray(), ==, true);
				DMibExpect(Array["$value"][0].f_Integer(), ==, 1);
				DMibExpect(Array["$value"][2].f_Integer(), ==, 3);

				auto Scalar = CEJsonWithMeta::fs_FromStringYamlFlow("{$type: \"Thing\", $value: 42}");
				DMibExpect(Scalar.f_IsObject(), ==, true);
				DMibExpect(Scalar["$type"].f_String(), ==, "Thing");
				DMibExpect(Scalar["$value"].f_Integer(), ==, 42);

				auto Reversed = CEJsonWithMeta::fs_FromStringYamlFlow("{$value: \"hi\", $type: \"Thing\"}");
				DMibExpect(Reversed.f_IsObject(), ==, true);
				DMibExpect(Reversed["$type"].f_String(), ==, "Thing");
				DMibExpect(Reversed["$value"].f_String(), ==, "hi");

				auto Reparsed = CEJsonWithMeta::fs_FromStringYamlFlow(Object.f_ToStringYamlFlow());
				DMibExpect(Reparsed.f_IsObject(), ==, true);
				DMibExpect(Reparsed["$type"].f_String(), ==, "Thing");
				DMibExpect(Reparsed["$value"]["x"].f_Integer(), ==, 1);
				DMibExpect(Reparsed["$value"]["y"].f_Integer(), ==, 2);
			};

			DMibTestCategory("ComplexKeyRejected")
			{
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYamlBlock
						(
							"key: 1\n"
							"? - one\n"
							": value\n"
						)
						, fs_MakeParseException("complex YAML keys not supported", 2, 3, 9)
					)
				;
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYamlBlock
						(
							"key: 1\n"
							"? [1, 2]\n"
							": value\n"
						)
						, fs_MakeParseException("complex YAML keys not supported", 2, 3, 9)
					)
				;
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYamlBlock
						(
							"key: 1\n"
							"? - one\n"
							"  - two\n"
							": value\n"
						)
						, fs_MakeParseException("complex YAML keys not supported", 2, 3, 9)
					)
				;
				DMibExpectException
					(
						CJsonWithoutMeta::fs_FromStringYamlBlock
						(
							"key: 1\n"
							"? {a: 1, b: 2}\n"
							": value\n"
						)
						, fs_MakeParseException("complex YAML keys not supported", 2, 3, 9)
					)
				;
			};

			DMibTestCategory("BlockRoundTripWithComments")
			{
				auto Json = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"# top leading\n"
						"a: 1 # a-line\n"
						"b: # b-key\n"
						"  c: 2 # c-line\n"
						"items:\n"
						"  # item leading\n"
						"  - one\n"
						"  - two # two-line\n"
						"# trailing\n"
					)
				;
				DMibExpect(Json.f_Yaml().f_LeadingComment(), ==, "# top leading\n");
				DMibExpect(Json["a"].f_Yaml().f_LineComment(), ==, " # a-line");
				DMibExpect(Json["b"]["c"].f_Yaml().f_LineComment(), ==, " # c-line");
				DMibExpect(Json["items"][0].f_Yaml().f_LeadingComment(), ==, "  # item leading\n");
				DMibExpect(Json["items"][1].f_Yaml().f_LineComment(), ==, " # two-line");
				DMibExpect
					(
						Json.f_ToStringYaml()
						, ==
						, "# top leading\n"
						"a: 1 # a-line\n"
						"b: # b-key\n"
						"  c: 2 # c-line\n"
						"items:\n"
						"  # item leading\n"
						"  - one\n"
						"  - two # two-line\n"
						"# trailing\n"
					)
				;
			};

			DMibTestCategory("MixedRoundTripWithComments")
			{
				auto Json = CJsonWithMeta::fs_FromStringYaml
					(
						"# header\n"
						"point: {x: 1, y: 2} # flow-line\n"
						"items: [10, 20] # arr-line\n"
						"# leading-shape\n"
						"shape:\n"
						"  edges:\n"
						"    - {a: 1, b: 2} # edge1\n"
						"    - {a: 3, b: 4}\n"
					)
				;

				DMibExpect(Json.f_Yaml().f_LeadingComment(), ==, "# header\n");
				DMibExpect(Json["point"].f_Yaml().f_LineComment(), ==, " # flow-line");
				DMibExpect(Json["items"].f_Yaml().f_LineComment(), ==, " # arr-line");
				DMibExpect(Json["shape"]["edges"][0].f_Yaml().f_LineComment(), ==, " # edge1");

				if constexpr (tf_bOrdered)
				{
					DMibExpect
						(
							Json.f_ToStringYaml()
							, ==
							, "# header\n"
							"point: {x: 1, y: 2} # flow-line\n"
							"items: [10, 20] # arr-line\n"
							"# leading-shape\n"
							"shape:\n"
							"  edges:\n"
							"    - {a: 1, b: 2} # edge1\n"
							"    - {a: 3, b: 4}\n"
						)
					;
				}
				else
				{
					DMibExpect
						(
							Json.f_ToStringYaml()
							, ==
							, "# header\n"
							"items: [10, 20] # arr-line\n"
							"point: {x: 1, y: 2} # flow-line\n"
							"# leading-shape\n"
							"shape:\n"
							"  edges:\n"
							"    - {a: 1, b: 2} # edge1\n"
							"    - {a: 3, b: 4}\n"
						)
					;
				}
			};

			DMibTestCategory("JsonCommentConversion")
			{
				using CJsonWithComments = TCConditional<tf_bOrdered, CJsonOrderedWithComments, CJsonSortedWithComments>;
				using CEJsonWithComments = TCConditional<tf_bOrdered, CEJsonOrderedWithComments, CEJsonSortedWithComments>;

				auto JsonC = CJsonWithComments::fs_FromStringJsonC
					(
						"// header\n"
						"{\n"
						"	// section\n"
						"	\"a\": 1, // a-line\n"
						"	\"b\":\n"
						"	[\n"
						"		// item leading\n"
						"		2,\n"
						"		3 // three\n"
						"	]\n"
						"}\n"
						"// footer\n"
					)
				;

				auto Yaml = CJsonWithMeta::fs_FromCompatible(JsonC);
				DMibExpect(Yaml.f_Yaml().f_LeadingComment(), ==, "# header\n");
				DMibExpect(Yaml["a"].f_Yaml().f_LineComment(), ==, " # a-line");
				DMibExpect(Yaml["b"][0].f_Yaml().f_LeadingComment(), ==, "# item leading\n");
				DMibExpect(Yaml["b"][1].f_Yaml().f_LineComment(), ==, " # three");
				DMibExpect(Yaml.f_Yaml().f_TrailingComment(), ==, "# footer\n");
				DMibExpect
					(
						Yaml.f_ToStringYaml()
						, ==
						, "# header\n"
						"# section\n"
						"a: 1 # a-line\n"
						"b:\n"
						"  # item leading\n"
						"  - 2\n"
						"  - 3 # three\n"
						"# footer\n"
					)
				;

				auto RoundTripped = CJsonWithComments::fs_FromCompatible(Yaml);
				DMibExpect
					(
						RoundTripped.f_ToStringJsonC()
						, ==
						, "// header\n"
						"{\n"
						"	// section\n"
						"	\"a\": 1, // a-line\n"
						"	\"b\": [\n"
						"		// item leading\n"
						"		2,\n"
						"		3 // three\n"
						"	]\n"
						"}\n"
						"// footer\n"
					)
				;

				auto Yaml2 = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"# top\n"
						"a: 1 # a-line\n"
						"# b-lead\n"
						"b:\n"
						"  c: 2 # c-line\n"
						"# tail\n"
					)
				;

				auto JsonC2 = CJsonWithComments::fs_FromCompatible(Yaml2);
				DMibExpect
					(
						JsonC2.f_ToStringJsonC()
						, ==
						, "// top\n"
						"{\n"
						"	\"a\": 1, // a-line\n"
						"	// b-lead\n"
						"	\"b\": {\n"
						"		\"c\": 2 // c-line\n"
						"	}\n"
						"	// tail\n"
						"}"
					)
				;

				auto YamlCycle = CJsonWithMeta::fs_FromCompatible(JsonC2);
				DMibExpect
					(
						YamlCycle.f_ToStringYaml()
						, ==
						, "# top\n"
						"a: 1 # a-line\n"
						"# b-lead\n"
						"b:\n"
						"  c: 2 # c-line\n"
						"# tail\n"
					)
				;

				auto ExtendedJsonC = CEJsonWithComments::fs_FromStringJsonC
					(
						"{\n"
						"	// when\n"
						"	\"Time\": {\"$date\": 1672628645000}, // time-line\n"
						"	\"Value\": 5\n"
						"}\n"
					)
				;

				auto ExtendedYaml = CEJsonWithMeta::fs_FromCompatible(ExtendedJsonC);
				DMibExpect(ExtendedYaml["Value"].f_Integer(), ==, 5);
				DMibExpect(ExtendedYaml["Time"].f_IsDate(), ==, true);
				DMibExpect(ExtendedYaml["Time"].f_Yaml().f_LineComment(), ==, " # time-line");

				auto JsonCMoveSource = JsonC;
				auto YamlMoved = CJsonWithMeta::fs_FromCompatible(fg_Move(JsonCMoveSource));
				DMibExpect(YamlMoved.f_ToStringYaml(), ==, Yaml.f_ToStringYaml());

				auto YamlMoveSource = Yaml;
				auto JsonCMoved = CJsonWithComments::fs_FromCompatible(fg_Move(YamlMoveSource));
				DMibExpect(JsonCMoved.f_ToStringJsonC(), ==, RoundTripped.f_ToStringJsonC());

				auto BlockJsonC = CJsonWithComments::fs_FromStringJsonC
					(
						"/* header block */\n"
						"{\n"
						"	/* multi\n"
						"	   line */\n"
						"	\"a\": 1, /* same-line */\n"
						"	\"b\": 2, /* tail same-line */\n"
						"	/* key-note */ \"c\": 3,\n"
						"	\"d\": /* value-note */ 4\n"
						"}\n"
					)
				;

				auto BlockYaml = CJsonWithMeta::fs_FromCompatible(BlockJsonC);
				DMibExpect(BlockYaml.f_Yaml().f_LeadingComment(), ==, "# header block\n");
				DMibExpect(BlockYaml["a"].f_Yaml().f_LineComment(), ==, " # same-line");
				DMibExpect(BlockYaml["b"].f_Yaml().f_LineComment(), ==, " # tail same-line");
				DMibExpect
					(
						BlockYaml.f_ToStringYaml()
						, ==
						, "# header block\n"
						"# multi\n"
						"# line\n"
						"a: 1 # same-line\n"
						"b: 2 # tail same-line\n"
						"# key-note\n"
						"c: 3\n"
						"# value-note\n"
						"d: 4\n"
					)
				;

				auto BlockRoundTripped = CJsonWithComments::fs_FromCompatible(fg_Move(BlockYaml));
				DMibExpect
					(
						BlockRoundTripped.f_ToStringJsonC()
						, ==
						, "// header block\n"
						"{\n"
						"	// multi\n"
						"	// line\n"
						"	\"a\": 1, // same-line\n"
						"	\"b\": 2, // tail same-line\n"
						"	// key-note\n"
						"	\"c\": 3,\n"
						"	// value-note\n"
						"	\"d\": 4\n"
						"}"
					)
				;

				auto MultiLineJsonC = CJsonWithComments::fs_FromStringJsonC
					(
						"{\n"
						"	\"a\": 1, /* first\n"
						"	second */\n"
						"	\"b\": 2 /* tail first\n"
						"	tail second */\n"
						"}\n"
					)
				;

				auto MultiLineYaml = CJsonWithMeta::fs_FromCompatible(MultiLineJsonC);
				DMibExpect(MultiLineYaml["a"].f_Yaml().f_LineComment(), ==, "");
				DMibExpect(MultiLineYaml["a"].f_Yaml().f_TrailingComment(), ==, "# first\n# second\n");
				DMibExpect(MultiLineYaml["b"].f_Yaml().f_LineComment(), ==, "");
				DMibExpect(MultiLineYaml["b"].f_Yaml().f_TrailingComment(), ==, "# tail first\n# tail second\n");

				auto MultiLineYamlText = MultiLineYaml.f_ToStringYaml();
				DMibExpect
					(
						MultiLineYamlText
						, ==
						, "a: 1\n"
						"# first\n"
						"# second\n"
						"b: 2\n"
						"# tail first\n"
						"# tail second\n"
					)
				;
				DMibExpect(CJsonWithMeta::fs_FromStringYaml(MultiLineYamlText).f_ToStringYaml(), ==, MultiLineYamlText);

				auto MultiLineRoundTripped = CJsonWithComments::fs_FromCompatible(fg_Move(MultiLineYaml));
				auto MultiLineJsonCText = MultiLineRoundTripped.f_ToStringJsonC();
				DMibExpect
					(
						MultiLineJsonCText
						, ==
						, "{\n"
						"	\"a\": 1,\n"
						"	// first\n"
						"	// second\n"
						"	\"b\": 2\n"
						"	// tail first\n"
						"	// tail second\n"
						"}"
					)
				;
				DMibExpect(CJsonWithComments::fs_FromStringJsonC(MultiLineJsonCText).f_ToStringJsonC(), ==, MultiLineJsonCText);
			};
		};
	}

	void CYaml_Tests::f_DoTests()
	{
		f_DoTestsImpl<true>("Ordered");
		f_DoTestsImpl<false>("Sorted");
	}

	DMibTestRegister(CYaml_Tests, Malterlib::Encoding);
}
