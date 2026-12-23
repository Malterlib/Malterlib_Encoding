// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	// Only the first line can go on a block scalar header. Subsequent lines must stay outside the scalar body.
	template <typename tf_CValue>
	void fg_SetYamlFlowPostComment(tf_CValue &_Value, uch8 const *_pAfterValue, NStr::CStr &&_Comment)
	{
		if (_Comment.f_IsEmpty())
			return;

		while (*_pAfterValue == ' ' || *_pAfterValue == '\t')
			++_pAfterValue;
		if (*_pAfterValue == '\r' || *_pAfterValue == '\n')
		{
			// A blank line separates this note from the next sibling if the collection is emitted in block style.
			_Value.f_Yaml().f_SetTrailingComment(fg_YamlCommentAtNodeIndent(_Comment) + "\n");

			return;
		}

		auto iBreak = _Comment.f_FindChar('\n');
		if (iBreak >= 0 && umint(iBreak + 1) < _Comment.f_GetLen())
		{
			_Value.f_Yaml().f_SetTrailingComment(fg_YamlCommentAtNodeIndent(_Comment.f_Extract(iBreak + 1)) + "\n");
			_Comment = _Comment.f_Left(iBreak);
		}

		// Comments on property lines precede the comment on the content line.
		fg_NormalizeYamlLineCommentForStorage(_Comment);
		_Value.f_Yaml().f_SetLineComment(_Value.f_Yaml().f_LineComment() + _Comment);
	}

	inline bool fg_IsYamlFlowIndicatorEnd(uch8 _Character)
	{
		return fg_IsYamlSeparation(_Character) || gc_YamlFlowIndicators.m_rContains[_Character];
	}

	// A quoted key or flow collection permits an adjacent value, as in {"key":1}. A plain key needs separation or a flow delimiter.
	inline bool fg_IsYamlFlowKeyEnd(uch8 const *_pParse, uch8 const *_pKey)
	{
		if (*_pParse != ':')
			return false;

		if (fg_IsYamlFlowIndicatorEnd(_pParse[1]))
			return true;

		auto pContent = fg_SkipYamlProperties(_pKey);

		return *pContent == '"' || *pContent == '\'' || *pContent == '[' || *pContent == '{';
	}

	// Stop before the delimiter or line break. Return true at a line break so the caller can check for continuation lines.
	template <typename tf_CParseContext>
	inline_always bool fg_ScanYamlFlowPlainLine(uch8 const * &o_pParse, uch8 const *_pTokenStart, tf_CParseContext &_Context)
	{
		for (;; ++o_pParse)
		{
			while (!gc_YamlFlowPlainStops.m_rContains[*o_pParse])
				++o_pParse;

			switch (*o_pParse)
			{
			case 0:
			case ',':
			case ']':
			case '}':
				return false;
			case '\r':
			case '\n':
				return true;
			case '[':
			case '{':
				fg_ThrowYamlParseError(_Context, "YAML flow plain scalar cannot contain a flow indicator", o_pParse);
				break;
			case '#':
				if (o_pParse == _pTokenStart || o_pParse[-1] == ' ' || o_pParse[-1] == '\t')
					return false;
				break;
			case ':':
				if (fg_IsYamlFlowIndicatorEnd(o_pParse[1]))
					return false;
				break;
			}
		}
	}

	// Fold one line break to a space and each intervening blank line to a line feed.
	template <typename tf_CParseContext>
	inline_never void fg_ParseYamlFoldedPlainScalar(NStr::CStr &o_Token, uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		NStr::CStr::CAppender Appender(o_Token);
		while (true)
		{
			auto pLineStart = o_pParse;
			bool bAtLineBreak = fg_ScanYamlFlowPlainLine(o_pParse, pLineStart, _Context);

			Appender.f_AddString(reinterpret_cast<ch8 const *>(pLineStart), fg_TrimYamlLineEnd(pLineStart, o_pParse) - pLineStart);

			if (!bAtLineBreak)
				return;

			auto pContent = o_pParse;
			umint nEmptyLines = fg_SkipYamlFlowLineBreak<EYamlFlowText::mc_Tokens>(pContent, _Context);

			// Leave the comment for the enclosing collection.
			if (!*pContent || *pContent == '#')
				return;

			if (*pContent == ',' || *pContent == ']' || *pContent == '}' || (*pContent == ':' && fg_IsYamlFlowIndicatorEnd(pContent[1])))
				return;

			if (nEmptyLines == 0)
				Appender += ' ';

			for (umint iEmptyLine = 0; iEmptyLine < nEmptyLines; ++iEmptyLine)
				Appender += '\n';

			o_pParse = pContent;
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowNode(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors);

	// Parse a one-entry mapping in a flow sequence. At '?' the key is still to come. At ':' o_Value already holds the key, if present.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_never void fg_ParseYamlFlowPair(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, uch8 const *_pEntryStart)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		fg_EnterYamlCollection(_Context, _pEntryStart);
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		auto pKeyStart = _pEntryStart;
		bool bExplicitKey = *_pEntryStart == '?' && fg_IsYamlFlowIndicatorEnd(_pEntryStart[1]);
		CMetadataString KeyComment;
		if (bExplicitKey)
		{
			++pParse;
			fg_SkipYamlSeparation<true>(pParse, _Context, KeyComment);

			pKeyStart = pParse;
			if (*pParse != ':' || !fg_IsYamlFlowIndicatorEnd(pParse[1]))
			{
				_Context.m_bInMappingKey = true;
				fg_ParseYamlFlowNode(o_Value, pParse, _Context, _Anchors);
				_Context.m_bInMappingKey = false;
			}

			fg_SkipYamlSeparation<true>(pParse, _Context, KeyComment);
		}
		else
		{
			for (auto pScan = _pEntryStart; pScan != pParse; ++pScan)
			{
				if (*pScan == '\r' || *pScan == '\n')
					fg_ThrowYamlParseError(_Context, "An implicit YAML key must fit on one line", pScan);
			}

			fg_CheckYamlImplicitKeyLength(_Context, _pEntryStart, pParse);
		}

		CMetadataString KeyLeadingComment;
		CMetadataString KeyLineComment;
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			KeyLeadingComment = o_Value.f_Yaml().f_LeadingComment() + KeyComment;
			KeyLineComment = o_Value.f_Yaml().f_LineComment();
		}

		CYamlMappingKey Key;
		fg_SetYamlKeyFromNode(Key, fg_Move(o_Value), _Context, pKeyStart);

		o_Value = tf_CValue(EJsonType_Object);
		auto &Entry = fg_CreateYamlMember(o_Value, fg_Move(Key), _Context, pKeyStart);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Flow);
			Entry.f_KeyYaml().f_SetLeadingComment(fg_Move(KeyLeadingComment));
			Entry.f_KeyYaml().f_SetLineComment(fg_Move(KeyLineComment));
		}

		if (!fg_IsYamlFlowKeyEnd(pParse, pKeyStart))
		{
			fg_SetYamlMissingValue(Entry.f_Value(), pParse, _Context);

			return;
		}

		++pParse;
		fg_ParseYamlValueWithHooks
			(
				Entry.f_Value()
				, pParse
				, _Context
				, [&] inline_always_lambda
				{
					fg_ParseYamlFlowNode(Entry.f_Value(), pParse, _Context, _Anchors);
				}
			)
		;

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			fg_SeparateYamlValueComment(Entry);
	}

	// Block-only mode accepts [] and {} because empty collections have no block representation.
	template <typename tf_CParseContext>
	inline_always void fg_CheckYamlFlowStyle(tf_CParseContext &_Context, uch8 const *_pStart)
	{
		if constexpr (!tf_CParseContext::mc_bAllowFlowStyle)
		{
			auto pEnd = _pStart + 1;
			while (*pEnd == ' ' || *pEnd == '\t')
				++pEnd;

			if (*pEnd != (*_pStart == '[' ? ']' : '}'))
				fg_ThrowYamlParseError(_Context, "Flow-style YAML is not allowed in this context", _pStart);
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowSequence(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		fg_CheckYamlFlowStyle(_Context, pParse);

		++pParse;

		++_Context.m_nFlowDepth;
		fg_EnterYamlCollection(_Context, o_pParse);
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_nFlowDepth;
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		o_Value.f_SetType(EJsonType_Array);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(tf_CParseContext::mc_bAllowFlowStyle ? EYamlNodeStyle_Flow : EYamlNodeStyle_Block);

		CMetadataString PendingLeadingComment;
		fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);

		while (*pParse && *pParse != ']')
		{
			if (*pParse == ',')
				fg_ThrowYamlParseError(_Context, "Empty entry in YAML flow sequence", pParse);

			auto pEntryStart = pParse;
			auto &Child = o_Value.f_Insert();

			fg_ParseYamlValueWithHooks
				(
					Child
					, pParse
					, _Context
					, [&] inline_always_lambda
					{
						if ((*pParse == '?' || *pParse == ':') && fg_IsYamlFlowIndicatorEnd(pParse[1]))
						{
							fg_ParseYamlFlowPair(Child, pParse, _Context, _Anchors, pEntryStart);

							return;
						}

						fg_ParseYamlFlowNode(Child, pParse, _Context, _Anchors);

						// An implicit key and its colon must share a line.
						auto pAfterKey = pParse;
						while (*pAfterKey == ' ' || *pAfterKey == '\t')
							++pAfterKey;

						if (fg_IsYamlFlowKeyEnd(pAfterKey, pEntryStart))
						{
							pParse = pAfterKey;
							fg_ParseYamlFlowPair(Child, pParse, _Context, _Anchors, pEntryStart);
						}
					}
				)
			;

			auto pAfterValue = pParse;
			CMetadataString PostComment;
			fg_SkipYamlSeparation<true>(pParse, _Context, PostComment);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!PendingLeadingComment.f_IsEmpty())
					Child.f_Yaml().f_SetLeadingComment(PendingLeadingComment + Child.f_Yaml().f_LeadingComment());

				PendingLeadingComment = {};
				fg_SetYamlFlowPostComment(Child, pAfterValue, fg_Move(PostComment));
			}

			if (*pParse == ',')
			{
				++pParse;
				fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (*pParse == ']' && !PendingLeadingComment.f_IsEmpty())
						fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(Child, fg_YamlCommentAtNodeIndent(PendingLeadingComment));
				}

				continue;
			}

			break;
		}

		if (*pParse != ']')
			fg_ThrowYamlParseError(_Context, "Missing closing ] for YAML sequence", pParse);

		// An empty collection has no entry to carry this comment.
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (o_Value.f_Array().f_IsEmpty() && !PendingLeadingComment.f_IsEmpty())
				o_Value.f_Yaml().f_SetLeadingComment(fg_Move(PendingLeadingComment));
		}

		++pParse;
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowMapping(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		fg_CheckYamlFlowStyle(_Context, pParse);

		++pParse;

		++_Context.m_nFlowDepth;
		fg_EnterYamlCollection(_Context, o_pParse);
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_nFlowDepth;
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		o_Value.f_SetType(EJsonType_Object);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(tf_CParseContext::mc_bAllowFlowStyle ? EYamlNodeStyle_Flow : EYamlNodeStyle_Block);

		CMetadataString PendingLeadingComment;
		fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);

		while (*pParse && *pParse != '}')
		{
			if (*pParse == ',')
				fg_ThrowYamlParseError(_Context, "Empty entry in YAML flow mapping", pParse);

			if (*pParse == '?' && fg_IsYamlFlowIndicatorEnd(pParse[1]))
			{
				++pParse;
				fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);
			}

			auto pKeyStart = pParse;
			CYamlMappingKey Key;

			while (*pParse == '!' || *pParse == '&')
			{
				uch8 const *pWhitespaceStart = nullptr;
				fg_ParseYamlProperties(pParse, _Context, Key.m_AnchorName, Key.m_TagHandle, Key.m_TagSuffix, Key.m_TagResolved, pWhitespaceStart);
				pParse = pWhitespaceStart;
				fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);
			}

			if (*pParse == '\'')
			{
				Key.m_ScalarStyle = EYamlScalarStyle_SingleQuoted;
				fg_ParseYamlSingleQuotedScalar(Key.m_Key, pParse, _Context);
			}
			else if (*pParse == '"')
			{
				Key.m_ScalarStyle = EYamlScalarStyle_DoubleQuoted;
				fg_ParseYamlDoubleQuotedScalar(Key.m_Key, pParse, _Context);
			}
			else if (*pParse == '*')
				fg_ParseYamlAliasKey(Key, pParse, _Context, _Anchors, pKeyStart);
			else
			{
				if (*pParse == '[' || *pParse == '{')
					fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", pParse);

				auto pKeyTextStart = pParse;
				if (fg_ScanYamlFlowPlainLine(pParse, pKeyTextStart, _Context))
				{
					pParse = pKeyTextStart;
					fg_ParseYamlFoldedPlainScalar(Key.m_Key, pParse, _Context);
				}
				else
					Key.m_Key = fg_MakeYamlTrimmedString(pKeyTextStart, pParse);

				if (pParse != pKeyTextStart && fg_IsYamlIndicatorBeforePlainScalar(pKeyTextStart, true))
					fg_ThrowYamlParseError(_Context, "This indicator cannot start a YAML plain scalar", pKeyTextStart);
			}

			fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);

			bool bAdjacentValue = Key.m_ScalarStyle != EYamlScalarStyle_Plain;
			bool bHasValue = *pParse == ':' && (bAdjacentValue || fg_IsYamlFlowIndicatorEnd(pParse[1]));
			if (!bHasValue && *pParse != ',' && *pParse != '}')
				fg_ThrowYamlParseError(_Context, "Expected ':' after YAML mapping key", pParse);

			fg_ResolveYamlKey(Key, _Context, _Anchors, pKeyStart);
			auto &Entry = fg_CreateYamlMember(o_Value, fg_Move(Key), _Context, pKeyStart);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!PendingLeadingComment.f_IsEmpty())
					Entry.f_KeyYaml().f_SetLeadingComment(fg_Move(PendingLeadingComment));
			}

			if (bHasValue)
			{
				++pParse;
				fg_ParseYamlValueWithHooks
					(
						Entry.f_Value()
						, pParse
						, _Context
						, [&] inline_always_lambda
						{
							fg_ParseYamlFlowNode(Entry.f_Value(), pParse, _Context, _Anchors);
						}
					)
				;

				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					fg_SeparateYamlValueComment(Entry);
			}
			else
				fg_SetYamlMissingValue(Entry.f_Value(), pParse, _Context);

			auto pAfterValue = pParse;
			CMetadataString PostComment;
			fg_SkipYamlSeparation<true>(pParse, _Context, PostComment);
			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				fg_SetYamlFlowPostComment(Entry.f_Value(), pAfterValue, fg_Move(PostComment));

			if (*pParse == ',')
			{
				++pParse;
				fg_SkipYamlSeparation<true>(pParse, _Context, PendingLeadingComment);
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (*pParse == '}' && !PendingLeadingComment.f_IsEmpty())
						fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(Entry.f_Value(), fg_YamlCommentAtNodeIndent(PendingLeadingComment));
				}

				continue;
			}

			break;
		}

		if (*pParse != '}')
			fg_ThrowYamlParseError(_Context, "Missing closing } for YAML mapping", pParse);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (o_Value.f_Object().f_IsEmpty() && !PendingLeadingComment.f_IsEmpty())
				o_Value.f_Yaml().f_SetLeadingComment(fg_Move(PendingLeadingComment));
		}

		++pParse;
	}

	template <typename tf_CValue, typename tf_CParseContext>
	inline_never auto fg_ParseYamlFlowProperties
		(
			uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, TCYamlNodeProperties<tf_CValue, tf_CParseContext> &o_Properties
		)
		-> void
	{
		while (*o_pParse == '!' || *o_pParse == '&')
		{
			o_Properties.f_Parse(o_pParse, _Context, _Anchors);

			if (*o_pParse == '#')
			{
				while (*o_pParse && *o_pParse != '\r' && *o_pParse != '\n')
					++o_pParse;

				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					o_Properties.m_LineComment += NStr::CStr(reinterpret_cast<ch8 const *>(o_Properties.m_pEnd), o_pParse - o_Properties.m_pEnd);
			}

			fg_SkipYamlSeparation<true>(o_pParse, _Context, o_Properties.m_LeadingComment);

			if (*o_pParse == '*')
				fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", o_pParse);
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlFlowNode(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		TCYamlNodeProperties<tf_CValue, tf_CParseContext> Properties;

		fg_SkipYamlSeparation<true>(o_pParse, _Context, Properties.m_LeadingComment);

		if (*o_pParse == '!' || *o_pParse == '&')
			fg_ParseYamlFlowProperties(o_pParse, _Context, _Anchors, Properties);

		if (*o_pParse == '*')
			fg_ParseYamlAliasNode(o_Value, o_pParse, _Context, _Anchors);
		else if (!fg_ParseYamlFlowOrQuotedContent(o_Value, o_pParse, _Context, _Anchors, Properties))
		{
			auto pTokenStart = o_pParse;

			// A ':' after properties can delimit an empty key.
			if (fg_IsYamlIndicatorBeforePlainScalar(o_pParse, true) && (*o_pParse != ':' || Properties.f_IsEmpty()))
				fg_ThrowYamlParseError(_Context, "This indicator cannot start a YAML plain scalar", o_pParse);

			bool bFolded = fg_ScanYamlFlowPlainLine(o_pParse, pTokenStart, _Context);

			bool bMappingKey = fg_IsYamlKeyNode(_Context, o_pParse);
			if (bFolded)
			{
				o_pParse = pTokenStart;
				NStr::CStr Token;
				fg_ParseYamlFoldedPlainScalar(Token, o_pParse, _Context);
				fg_SetYamlScalar(o_Value, Token, EYamlScalarStyle_Plain, Properties.m_TagResolved, _Context, pTokenStart, bMappingKey);
			}
			else
			{
				auto Token = fg_MakeYamlTrimmedStringPtr(pTokenStart, o_pParse);
				fg_SetYamlScalar(o_Value, Token, EYamlScalarStyle_Plain, Properties.m_TagResolved, _Context, pTokenStart, bMappingKey);
			}

			if (bMappingKey)
				Properties.f_CloseKeyAnchor(o_Value, EYamlScalarStyle_Plain, _Context, _Anchors);
		}

		Properties.f_Apply(o_Value, _Context, _Anchors, false);
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlRootNode(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		if (fg_AtYamlDocumentMarker(o_pParse, _Context.m_pStartParse))
		{
			o_Value = nullptr;

			return;
		}

		// A block collection must start on its own line, even after a document start marker.
		auto pLine = o_pParse;
		while (!fg_AtYamlLineStart(pLine, _Context.m_pStartParse) && (pLine[-1] == ' ' || pLine[-1] == '\t'))
			--pLine;

		if (fg_AtYamlLineStart(pLine, _Context.m_pStartParse) && fg_YamlLineStartsBlockCollection(o_pParse))
		{
			if constexpr (!tf_CParseContext::mc_bAllowBlockStyle)
				fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", o_pParse);

			o_pParse = pLine;
			fg_ParseYamlBlockNode(o_Value, o_pParse, _Context, _Anchors, 0);
		}
		else
			fg_ParseYamlInlineOrNestedBlockValue(o_Value, o_pParse, _Context, _Anchors, 0, EYamlBlockValue::mc_ImplicitValue);
	}
}
