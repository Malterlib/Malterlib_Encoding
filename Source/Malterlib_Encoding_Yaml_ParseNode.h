// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename t_CValue>
	struct TCYamlAnchor
	{
		t_CValue m_Value;
		bool m_bOpen = false;
		bool m_bKeyText = false; // An alias used as a value must resolve the stored key text with its original tag and style.
		EYamlScalarStyle m_KeyStyle = EYamlScalarStyle_Plain;
		NStr::CStr m_KeyTagResolved;
		umint m_nDepth = 0;      // Maximum nesting of collections relative to this anchor
	};

	template <typename t_CValue>
	struct TCYamlAnchors
	{
		NContainer::TCVector<TCYamlAnchor<t_CValue>> m_Anchors;
		NContainer::TCMap<NStr::CStr, umint> m_LastByName;
	};

	template <typename t_CValue, typename t_CParseContext>
	struct TCYamlNodeProperties
	{
		using CMetadataString = TCConditional<t_CValue::mc_bPreserveYamlMetadata && t_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		bool f_IsEmpty() const;
		void f_Parse(uch8 const * &o_pParse, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors);
		void f_CloseKeyAnchor(t_CValue const &_Key, EYamlScalarStyle _Style, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors);
		void f_Apply(t_CValue &o_Value, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors, bool _bCommentToFirstChild);

		NStr::CStr m_AnchorName;
		NStr::CStr m_TagResolved;
		CMetadataString m_TagHandle;
		CMetadataString m_TagSuffix;
		CMetadataString m_LineComment;    // End-of-line comments on property lines
		CMetadataString m_LeadingComment; // Standalone comments before the content
		uch8 const *m_pEnd = nullptr;     // End of the last property, before any spaces belonging to its line comment
		umint m_iAnchor = 0;
		umint m_nOuterDeepest = 0;        // Enclosing depth maximum to restore when this anchor closes
		bool m_bAnchorOpen = false;
	};

	struct CYamlMappingKey
	{
		NStr::CStr m_Key;
		NStr::CStr m_AnchorName;
		NStr::CStr m_AliasName;
		NStr::CStr m_TagHandle;
		NStr::CStr m_TagSuffix;
		NStr::CStr m_TagResolved;
		EYamlScalarStyle m_ScalarStyle = EYamlScalarStyle_Plain;
	};

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_AttachYamlLeadingCommentToFirstChildOrValue(tf_CValue &o_Value, NStr::CStr &&_LeadingComment);

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowMapping(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors);

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowSequence(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors);

	template <typename tf_CParseContext, typename tf_CTagString>
	auto fg_ParseYamlProperties
		(
			uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, NStr::CStr &o_AnchorName
			, tf_CTagString &o_TagHandle
			, tf_CTagString &o_TagSuffix
			, NStr::CStr &o_TagResolved
			, uch8 const * &o_pWhitespaceStart
		)
		-> void
	;

	template <typename tf_CValue, typename tf_CParseContext>
	auto fg_ParseYamlInlineOrNestedBlockValue
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, umint _Indent
			, EYamlBlockValue _ValueKind = EYamlBlockValue::mc_Entry
		)
		-> void
	;
}
