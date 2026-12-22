// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/Yaml>
#include <Mib/CommandLine/AnsiEncodingParse>
#include <Mib/Test/Exception>

namespace
{
	using namespace NMib;
	using namespace NMib::NEncoding;

	struct CYamlFlowConvertNullToSpace : public NYaml::CFlowOnlyParseContext
	{
		static constexpr bool mc_bConvertNullToSpace = true;
	};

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
				auto Json = CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1} ...");
				DMibExpect(Json["a"].f_Integer(), ==, 1);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n--- {b: 2}"), fs_MakeParseException("multi-document streams not supported", 2, 1, 11));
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
						DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\nb: 1\n"), fs_MakeParseException("Cannot parse this YAML node in flow-only mode", 1, 10, 9));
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
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n--- b\n"), fs_MakeParseException("multi-document streams not supported", 2, 1, 4));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- &a\n--- b\n"), fs_MakeParseException("multi-document streams not supported", 2, 1, 7));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n---\nb\n"), fs_MakeParseException("multi-document streams not supported", 2, 1, 4));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- # c\n---\nkey: v\n"), fs_MakeParseException("multi-document streams not supported", 2, 1, 8));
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
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("---\n...\n--- 1\n"), fs_MakeParseException("multi-document streams not supported", 3, 1, 8));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n...\n---\nb: 2\n"), fs_MakeParseException("multi-document streams not supported", 3, 1, 9));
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

				DMibTestCategory("FlowOnlyContentAfterLineBreak")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\nfoo\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n\"foo\"\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!map\n{a: 1}\n"), ==, CJsonWithoutMeta::fs_FromString("{\"a\": 1}"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("[!!str\n foo]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("[!!str\n foo]"), ==, CJsonWithoutMeta::fs_FromString("[\"foo\"]"));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("--- &a\nfoo\n").f_String(), ==, "foo");
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- !!str\n- a\n"), fs_MakeParseException("Cannot parse this YAML node in flow-only mode", 1, 10, 9));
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

				DMibTestCategory("PlainScalarFirstCharacter")
				{
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml(",x\n"), fs_MakeParseException("Unsupported YAML indicator at this position", 1, 1, 0));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("]\n"), fs_MakeParseException("Unsupported YAML indicator at this position", 1, 1, 0));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("}x\n"), fs_MakeParseException("Unsupported YAML indicator at this position", 1, 1, 0));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- , a\n"), fs_MakeParseException("Unsupported YAML indicator at this position", 1, 5, 4));
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[&a\n - x]"), fs_MakeParseException("Unsupported YAML indicator at this position", 2, 2, 5));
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
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- |\nfoo\n---\nbar\n"), fs_MakeParseException("multi-document streams not supported", 3, 1, 10));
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

					DMibExpectException
						(
							CJsonWithoutMeta::fs_FromStringYaml("x:\n  foo\n  bar: 1\n")
							, fs_MakeParseException("Quote the YAML scalar to include a mapping separator", 3, 6, 14)
						)
					;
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
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("[\n? a\n]"), fs_MakeParseException("Unsupported YAML indicator at this position", 2, 1, 2));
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
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("message: Can't connect: timeout\n"), ==, CJsonWithoutMeta::fs_FromString("{\"message\": \"Can't connect: timeout\"}"));
					DMibExpect
						(
							CJsonWithoutMeta::fs_FromStringYaml("- message: Can't connect: timeout\n")
							, ==
							, CJsonWithoutMeta::fs_FromString("[{\"message\": \"Can't connect: timeout\"}]")
						)
					;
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

				DMibTestCategory("FlowOnlyRootChecks")
				{
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("foo # note: x\n").f_String(), ==, "foo");
					DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("'a: b'\n").f_String(), ==, "a: b");
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("--- |\n  x\n"), fs_MakeParseException("Block-style YAML is not allowed in this context", 1, 5, 4));
				};

				DMibTestCategory("MarkersAfterPropertiesAndMappings")
				{
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("a: 1\n--- b: 2\n"), fs_MakeParseException("multi-document streams not supported", 2, 1, 5));
					DMibExpect(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n&b\n...\n").f_String(), ==, "");
					DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- !!str\n&b\n---\nx\n"), fs_MakeParseException("multi-document streams not supported", 3, 1, 13));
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
				DMibExpect(ProgrammaticUserType.f_ToStringYamlFlow(), ==, "!Thing {literal: {$date: 477139811000}}");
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
				DMibExpect(ExtendedJsonUser.f_UserType().m_Value["literal"]["$escape"]["$date"].f_Integer(), ==, 5);
				if constexpr (tf_bOrdered)
					DMibExpect(ExtendedJsonUser.f_ToStringYamlFlow(), ==, "!Outer {x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}, bin: !!binary AAECAw==, literal: {$date: 5}}");
				else
					DMibExpect(ExtendedJsonUser.f_ToStringYamlFlow(), ==, "!Outer {bin: !!binary AAECAw==, literal: {$date: 5}, x: !Inner {y: !!timestamp 2024-01-15T12:00:00Z}}");

				auto ExtendedJsonUserMeta = CEJsonWithMeta::fs_FromStringYamlFlow(pFlowUserText);
				DMibExpect(ExtendedJsonUserMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUserMeta.f_UserType().m_Value["literal"]["$escape"]["$date"].f_Integer(), ==, 5);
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
				DMibExpect(ExtendedJsonUserBlock.f_UserType().m_Value["literal"]["$escape"]["$date"].f_Integer(), ==, 5);

				auto ExtendedJsonUserBlockMeta = CEJsonWithMeta::fs_FromStringYamlBlock(pBlockUserText);
				DMibExpect(ExtendedJsonUserBlockMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["bin"]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonUserBlockMeta.f_UserType().m_Value["literal"]["$escape"]["$date"].f_Integer(), ==, 5);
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
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["x"]["$value"]["literal"]["$escape"]["$binary"].f_String(), ==, "keep");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"].f_IsArray(), ==, true);
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"][0]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonMixed.f_UserType().m_Value["list"][1]["$escape"]["$date"].f_Integer(), ==, 5);

				auto ExtendedJsonMixedMeta = CEJsonWithMeta::fs_FromStringYaml(pMixedText);
				DMibExpect(ExtendedJsonMixedMeta.f_IsUserType(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Type, ==, "Outer");
				DMibExpect(ExtendedJsonMixedMeta.f_Yaml().f_TagSuffix(), ==, "Outer");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$type"].f_String(), ==, "Inner");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$value"]["y"]["$date"].f_IsInteger(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["x"]["$value"]["literal"]["$escape"]["$binary"].f_String(), ==, "keep");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"].f_IsArray(), ==, true);
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"][0]["$binary"].f_String(), ==, "AAECAw==");
				DMibExpect(ExtendedJsonMixedMeta.f_UserType().m_Value["list"][1]["$escape"]["$date"].f_Integer(), ==, 5);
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
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("--- {a: 1}\n--- {b: 2}"), fs_MakeParseException("multi-document streams not supported", 2, 1, 11));

				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("\"a\\\n  b\"").f_String(), ==, "ab");
			};

			DMibTestCategory("RegressionTags")
			{
				auto LocalTaggedScalar = CEJsonWithMeta::fs_FromStringYamlFlow("!Thing 42");
				DMibExpect(LocalTaggedScalar.f_IsUserType(), ==, true);
				DMibExpect(LocalTaggedScalar.f_UserType().m_Type, ==, "Thing");
				DMibExpect(LocalTaggedScalar.f_UserType().m_Value.f_IsString(), ==, true);
				DMibExpect(LocalTaggedScalar.f_UserType().m_Value.f_String(), ==, "42");

				auto UnknownCoreTaggedScalar = CEJsonWithMeta::fs_FromStringYamlFlow("!!Foo 42");
				DMibExpect(UnknownCoreTaggedScalar.f_IsUserType(), ==, true);
				DMibExpect(UnknownCoreTaggedScalar.f_UserType().m_Value.f_IsString(), ==, true);
				DMibExpect(UnknownCoreTaggedScalar.f_UserType().m_Value.f_String(), ==, "42");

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
				auto Compact = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"root: a: 1\n"
						"  b: 2\n"
					)
				;
				DMibExpect(Compact["root"].f_IsObject(), ==, true);
				if (Compact["root"].f_IsObject())
				{
					DMibExpect(Compact["root"]["a"].f_IsInteger(), ==, true);
					if (Compact["root"]["a"].f_IsInteger())
						DMibExpect(Compact["root"]["a"].f_Integer(), ==, 1);

					DMibExpect(Compact["root"]["b"].f_IsInteger(), ==, true);
					if (Compact["root"]["b"].f_IsInteger())
						DMibExpect(Compact["root"]["b"].f_Integer(), ==, 2);
				}

				auto CompactSequence = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"items: - a\n"
						"  - b\n"
					)
				;
				DMibExpect(CompactSequence["items"].f_IsArray(), ==, true);
				if (CompactSequence["items"].f_IsArray())
				{
					DMibExpect(CompactSequence["items"][0].f_String(), ==, "a");
					DMibExpect(CompactSequence["items"][1].f_String(), ==, "b");
				}

				auto CommentedCompactSequence = CJsonWithMeta::fs_FromStringYamlBlock
					(
						"items: - a\n"
						"  # keep\n"
						"  - b\n"
					)
				;
				DMibExpect(CommentedCompactSequence["items"].f_Array()[1].f_Yaml().f_LeadingComment(), ==, "  # keep\n");
				DMibExpect(CommentedCompactSequence.f_ToStringYaml(), ==, "items:\n  - a\n  # keep\n  - b\n");

				auto EscapedWrapper = CEJsonWithMeta::fs_FromStringYamlFlow("{$escape: {$date: 5}}");
				DMibExpect(EscapedWrapper.f_IsObject(), ==, true);
				DMibExpect(EscapedWrapper["$escape"]["$date"].f_Integer(), ==, 5);
				DMibExpect(CEJsonWithMeta::fs_FromStringYamlFlow("{$date: \"bad\"}")["$date"].f_String(), ==, "bad");
			};

			DMibTestCategory("RegressionPayloadValidation")
			{
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int abc"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 9223372036854775808"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -9223372036854775809"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("9223372036854775808"), DMibErrorInstance("Number out of range"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("-9223372036854775809"), DMibErrorInstance("Number out of range"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("9223372036854775807").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("-9223372036854775808").f_Integer(), ==, TCLimitsInt<int64>::mc_Min);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0x8000000000000000"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0x8000000000000001"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0x7fffffffffffffff").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0x8000000000000000").f_Integer(), ==, TCLimitsInt<int64>::mc_Min);
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0o1000000000000000000000"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpectException(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0o1000000000000000000001"), DMibErrorInstance("Invalid YAML !!int scalar"));
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int 0o777777777777777777777").f_Integer(), ==, TCLimitsInt<int64>::mc_Max);
				DMibExpect(CJsonWithoutMeta::fs_FromStringYamlFlow("!!int -0o1000000000000000000000").f_Integer(), ==, TCLimitsInt<int64>::mc_Min);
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

				DMibExpectException(CJsonWithoutMeta::fs_FromStringYaml("%YAML 1.3\n--- 1"), fs_MakeParseException("Unsupported YAML directive", 1, 1, 0));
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
						JsonScalar.f_Yaml().f_SetScalarStyle(EYamlScalarStyle_Literal);
						DMibExpect(JsonScalar.f_ToStringYaml("  ", Flag).f_Trim(), ==, "|-\n  " + _Expected);

						CEJsonWithMeta ExtendedScalar(_Value);
						ExtendedScalar.f_Yaml().f_SetScalarStyle(EYamlScalarStyle_Folded);
						DMibExpect(ExtendedScalar.f_ToStringYaml("  ", Flag).f_Trim(), ==, ">-\n  " + _Expected);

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

				auto RoundsToNextSecond = NTime::CTimeConvert::fs_CreateTimeIntFrac(2024, 1, 15, 12, 0, 59, NTime::NPrivate::CConst::mc_FractionDividend - 1);
				DMibExpect(fg_FormatYamlTimestamp(RoundsToNextSecond), ==, "2024-01-15T12:01:00Z");

				auto NineDigitFraction = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00.999999999Z");
				DMibExpect(fg_FormatYamlTimestamp(NineDigitFraction.f_Date()), ==, "2024-01-15T12:00:00.999999999Z");

				auto TooManyFractionDigits = CEJsonWithMeta::fs_FromStringYamlFlow("!!timestamp 2024-01-15T12:00:00.9999999999Z");
				DMibExpect(fg_FormatYamlTimestamp(TooManyFractionDigits.f_Date()), ==, "2024-01-15T12:00:00.999999999Z");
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
				DMibExpect(FlowSequenceRound, ==, pFlowSequenceText);

				if (FlowSequenceRound == pFlowSequenceText)
				{
					auto FlowSequenceReparsed = CEJsonWithoutMeta::fs_FromStringYaml(FlowSequenceRound);
					DMibExpect(FlowSequence, ==, FlowSequenceReparsed);
					DMibExpect(FlowSequenceReparsed.f_ToStringYamlFlow(), ==, FlowSequenceRound);
				}

				auto pBlockSequenceText =
					"!Thing\n"
					"- {$date: 5}\n"
				;

				auto BlockSequence = CEJsonWithoutMeta::fs_FromStringYaml(pBlockSequenceText);
				DMibExpect(BlockSequence.f_IsUserType(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value.f_IsArray(), ==, true);
				DMibExpect(BlockSequence.f_UserType().m_Value[0].f_IsObject(), ==, true);

				auto BlockSequenceRound = BlockSequence.f_ToStringYaml();
				DMibExpect(BlockSequenceRound, ==, "!Thing [{$date: 5}]\n");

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
						, "!Outer {x: !Inner {$escape: !Inner {$escape: 1}}}"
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
						, "!Outer {x: !Inner {$escape: !Inner {$escape: 1}}}"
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
