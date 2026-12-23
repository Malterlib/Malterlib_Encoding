// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename t_CValue, typename t_CParseContext>
	bool TCYamlNodeProperties<t_CValue, t_CParseContext>::f_IsEmpty() const
	{
		return m_AnchorName.f_IsEmpty() && m_TagResolved.f_IsEmpty();
	}

	// Reuse the same properties across lines to detect duplicate tags and anchors and to open each anchor only once.
	template <typename t_CValue, typename t_CParseContext>
	void TCYamlNodeProperties<t_CValue, t_CParseContext>::f_Parse(uch8 const * &o_pParse, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors)
	{
		fg_ParseYamlProperties(o_pParse, _Context, m_AnchorName, m_TagHandle, m_TagSuffix, m_TagResolved, m_pEnd);

		if (!m_bAnchorOpen && !m_AnchorName.f_IsEmpty())
		{
			m_iAnchor = o_Anchors.m_Anchors.f_GetLen();
			fg_AddAnchor(o_Anchors, m_AnchorName);
			m_bAnchorOpen = true;
			m_nOuterDeepest = _Context.m_nDeepest;
			_Context.m_nDeepest = _Context.m_ObjectArrayParseDepth;
		}

		if (*o_pParse == '*')
			fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", o_pParse);
	}

	// Defer value resolution until an alias uses the key as a value. A valid string key can spell an out-of-range integer.
	template <typename t_CValue, typename t_CParseContext>
	auto TCYamlNodeProperties<t_CValue, t_CParseContext>::f_CloseKeyAnchor(t_CValue const &_Key, EYamlScalarStyle _Style, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors)
		-> void
	{
		if (!m_bAnchorOpen || !_Key.f_IsString())
			return;

		fg_SetYamlKeyAnchor(o_Anchors.m_Anchors[m_iAnchor], _Key.f_String(), _Style, m_TagResolved);
		m_bAnchorOpen = false;
		_Context.m_nDeepest = m_nOuterDeepest;
	}

	// With _bCommentToFirstChild, attach leading comments to the first child of a nonempty collection.
	template <typename t_CValue, typename t_CParseContext>
	void TCYamlNodeProperties<t_CValue, t_CParseContext>::f_Apply(t_CValue &o_Value, t_CParseContext &_Context, TCYamlAnchors<t_CValue> &o_Anchors, bool _bCommentToFirstChild)
	{
		if constexpr (!NTraits::cIsSame<CMetadataString, CEmpty>)
		{
			// The generator supplies the tag for undefined values.
			if (o_Value.f_IsValid() && (!m_TagHandle.f_IsEmpty() || !m_TagResolved.f_IsEmpty()))
				o_Value.f_Yaml().f_SetTag(fg_Move(m_TagHandle), fg_Move(m_TagSuffix), fg_Move(m_TagResolved));

			if (!m_AnchorName.f_IsEmpty())
				o_Value.f_Yaml().f_SetAnchor(fg_Move(m_AnchorName));

			// The property line precedes the content even though its comment is attached last.
			if (!m_LineComment.f_IsEmpty())
				o_Value.f_Yaml().f_SetLineComment(m_LineComment + o_Value.f_Yaml().f_LineComment());

			if (!m_LeadingComment.f_IsEmpty())
			{
				if (_bCommentToFirstChild)
					fg_AttachYamlLeadingCommentToFirstChildOrValue<t_CValue, t_CParseContext>(o_Value, fg_Move(m_LeadingComment));
				else
					o_Value.f_Yaml().f_SetLeadingComment(m_LeadingComment + o_Value.f_Yaml().f_LeadingComment());
			}
		}

		if (m_bAnchorOpen)
		{
			auto &Anchor = o_Anchors.m_Anchors[m_iAnchor];
			Anchor.m_Value = o_Value;
			Anchor.m_nDepth = _Context.m_nDeepest - _Context.m_ObjectArrayParseDepth;
			Anchor.m_bOpen = false;
			m_bAnchorOpen = false;
			_Context.m_nDeepest = fg_Max(_Context.m_nDeepest, m_nOuterDeepest);
		}
	}

	// Return the most recent matching anchor. An open anchor would make the alias cyclic.
	template <typename tf_CValue, typename tf_CParseContext>
	TCYamlAnchor<tf_CValue> const &fg_ParseYamlAlias(uch8 const * &o_pParse, NStr::CStr &o_Name, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		++o_pParse;
		o_Name = fg_ParseYamlAnchorName(o_pParse, _Context);

		auto *pAnchor = fg_FindAnchor(_Anchors, o_Name);
		if (!pAnchor)
			fg_ThrowYamlParseError(_Context, "Unknown YAML alias", o_pParse);

		if (pAnchor->m_bOpen)
			fg_ThrowYamlParseError(_Context, "cyclic alias not supported", o_pParse);

		return *pAnchor;
	}

	// A flow sequence can reveal a mapping key only after the scalar or alias, as in [a: b].
	template <typename tf_CParseContext>
	inline_always bool fg_IsYamlKeyNode(tf_CParseContext const &_Context, uch8 const *_pEnd)
	{
		if (_Context.m_bInMappingKey || _Context.m_nFlowDepth == 0)
			return _Context.m_bInMappingKey;

		while (*_pEnd == ' ' || *_pEnd == '\t')
			++_pEnd;

		return *_pEnd == ':';
	}

	// Once f_PreParse returns, an exception from _fParse still triggers f_PostParse.
	// If f_ParseAfterValue throws, cleanup stops before f_PostParse.
	template <typename tf_CValue, typename tf_CParseContext, typename tf_FParse>
	inline_always void fg_ParseYamlValueWithHooks(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, tf_FParse &&_fParse)
	{
		if constexpr (tf_CParseContext::mc_bCustomParse)
		{
			bool bSuccessful = false;
			_Context.template f_PreParse<tf_CParseContext>(o_Value, o_pParse);

			auto Cleanup = g_OnScopeExitWithException / [&]
				{
					if (bSuccessful)
						_Context.template f_ParseAfterValue<tf_CParseContext>(o_Value, o_pParse);
					_Context.template f_PostParse<tf_CParseContext>(o_Value, o_pParse);
				}
			;

			_fParse();
			bSuccessful = true;
		}
		else
			_fParse();
	}

	// A missing value still counts as a value for custom parse hooks.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_always void fg_SetYamlMissingValue(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		fg_ParseYamlValueWithHooks
			(
				o_Value
				, o_pParse
				, _Context
				, [&] inline_always_lambda
				{
					o_Value = nullptr;
				}
			)
		;
	}

	// An alias has its own metadata. Copying the anchor name would define it again.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_never void fg_ParseYamlAliasNode(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		NStr::CStr Name;
		auto const &Anchor = fg_ParseYamlAlias(o_pParse, Name, _Context, _Anchors);

		fg_SetYamlAliasValue(o_Value, Anchor, _Context, o_pParse, fg_IsYamlKeyNode(_Context, o_pParse));

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			o_Value.f_Yaml().f_ResetYamlMetadata();
			o_Value.f_Yaml().f_SetAlias(fg_Move(Name));
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	auto fg_ParseYamlAliasKey(CYamlMappingKey &o_Key, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, uch8 const *_pKeyStart) -> void
	{
		if (!o_Key.m_AnchorName.f_IsEmpty() || !o_Key.m_TagResolved.f_IsEmpty())
			fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", _pKeyStart);

		auto const &Anchor = fg_ParseYamlAlias(o_pParse, o_Key.m_AliasName, _Context, _Anchors);
		if (!Anchor.m_Value.f_IsString())
			fg_ThrowYamlParseError(_Context, "YAML mapping key must be a string", _pKeyStart);

		o_Key.m_Key = Anchor.m_Value.f_String();
		_Context.m_nAliasNodes += 1 + o_Key.m_Key.f_GetLen() / gc_YamlCopiedNodeBytes;
		fg_CheckYamlAliasNodes(_Context, o_pParse);
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_SetYamlKeyFromNode(CYamlMappingKey &o_Key, tf_CValue &&_Node, tf_CParseContext &_Context, uch8 const *_pKeyStart)
	{
		if (_Node.f_IsObject() || _Node.f_IsArray())
			fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", _pKeyStart);

		if (!_Node.f_IsString())
			fg_ThrowYamlParseError(_Context, "YAML mapping key must be a string", _pKeyStart);

		o_Key.m_Key = fg_Move(_Node.f_String());

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			auto Yaml = _Node.f_Yaml();
			o_Key.m_AnchorName = Yaml.f_Anchor();
			o_Key.m_AliasName = Yaml.f_Alias();
			o_Key.m_TagHandle = Yaml.f_TagHandle();
			o_Key.m_TagSuffix = Yaml.f_TagSuffix();
			o_Key.m_TagResolved = Yaml.f_TagResolved();
			o_Key.m_ScalarStyle = Yaml.f_ScalarStyle();
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	inline_always void fg_ResolveYamlKey(CYamlMappingKey &o_Key, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, uch8 const *_pKeyStart)
	{
		if (!o_Key.m_AliasName.f_IsEmpty())
			return;

		if (o_Key.m_ScalarStyle == EYamlScalarStyle_Plain || !o_Key.m_TagResolved.f_IsEmpty())
		{
			tf_CValue Value;
			fg_SetYamlScalar(Value, o_Key.m_Key, o_Key.m_ScalarStyle, o_Key.m_TagResolved, _Context, _pKeyStart, true);

			if (!Value.f_IsString())
				fg_ThrowYamlParseError(_Context, "YAML mapping key must be a string", _pKeyStart);

			if (!o_Key.m_TagResolved.f_IsEmpty())
				o_Key.m_Key = fg_Move(Value.f_String());
		}

		if (!o_Key.m_AnchorName.f_IsEmpty())
		{
			auto &Anchor = fg_AddAnchor(_Anchors, o_Key.m_AnchorName);
			fg_SetYamlKeyAnchor(Anchor, o_Key.m_Key, o_Key.m_ScalarStyle, o_Key.m_TagResolved);
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	inline_always auto &fg_CreateYamlMember(tf_CValue &o_Object, CYamlMappingKey &&_Key, tf_CParseContext &_Context, uch8 const *_pKeyStart)
	{
		if constexpr (!tf_CParseContext::mc_bAllowDuplicateKeys)
		{
			if (o_Object.f_Object().f_GetMember(_Key.m_Key))
				fg_ThrowYamlParseError(_Context, "Duplicate YAML mapping key", _pKeyStart);
		}

		auto &Entry = o_Object.f_Object().f_CreateMemberEntry(fg_Move(_Key.m_Key));

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (!_Key.m_AnchorName.f_IsEmpty())
				Entry.f_KeyYaml().f_SetAnchor(fg_Move(_Key.m_AnchorName));

			if (!_Key.m_AliasName.f_IsEmpty())
				Entry.f_KeyYaml().f_SetAlias(fg_Move(_Key.m_AliasName));

			if (!_Key.m_TagHandle.f_IsEmpty() || !_Key.m_TagResolved.f_IsEmpty())
				Entry.f_KeyYaml().f_SetTag(fg_Move(_Key.m_TagHandle), fg_Move(_Key.m_TagSuffix), fg_Move(_Key.m_TagResolved));

			Entry.f_KeyYaml().f_SetScalarStyle(_Key.m_ScalarStyle);
		}

		return Entry;
	}

	// Equal leading comments normally represent one shared comment. Vary the indentation when the input contains two copies.
	template <typename tf_CObjectEntry>
	void fg_SeparateYamlValueComment(tf_CObjectEntry &o_Entry)
	{
		auto const &KeyComment = o_Entry.f_KeyYaml().f_LeadingComment();
		if (!KeyComment.f_IsEmpty() && o_Entry.f_Value().f_Yaml().f_LeadingComment() == KeyComment)
			o_Entry.f_Value().f_Yaml().f_SetLeadingComment(" " + KeyComment);
	}

	// Return false without consuming input unless the node starts with a flow collection or a quoted scalar.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_always auto fg_ParseYamlFlowOrQuotedContent
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, TCYamlNodeProperties<tf_CValue, tf_CParseContext> &o_Properties
		)
		-> bool
	{
		switch (*o_pParse)
		{
		case '{':
		case '[':
			if (*o_pParse == '{')
				fg_ParseYamlFlowMapping(o_Value, o_pParse, _Context, _Anchors);
			else
				fg_ParseYamlFlowSequence(o_Value, o_pParse, _Context, _Anchors);

			if (!o_Properties.m_TagResolved.f_IsEmpty())
				fg_ApplyYamlCollectionTag(o_Value, o_Properties.m_TagResolved);

			return true;
		case '\'':
		case '"':
			{
				auto pStart = o_pParse;
				bool bSingle = *o_pParse == '\'';
				NStr::CStr Text;
				if (bSingle)
					fg_ParseYamlSingleQuotedScalar(Text, o_pParse, _Context);
				else
					fg_ParseYamlDoubleQuotedScalar(Text, o_pParse, _Context);

				auto Style = bSingle ? EYamlScalarStyle_SingleQuoted : EYamlScalarStyle_DoubleQuoted;
				bool bMappingKey = fg_IsYamlKeyNode(_Context, o_pParse);
				fg_SetYamlScalar(o_Value, fg_Move(Text), Style, o_Properties.m_TagResolved, _Context, pStart, bMappingKey);

				if (bMappingKey)
					o_Properties.f_CloseKeyAnchor(o_Value, Style, _Context, _Anchors);

				return true;
			}
		default: return false;
		}
	}
}
