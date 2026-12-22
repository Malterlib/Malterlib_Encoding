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

		fg_NormalizeYamlLineCommentForStorage(_Comment);
		_Value.f_Yaml().f_SetLineComment(fg_Move(_Comment));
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

		if constexpr (!tf_CParseContext::mc_bAllowFlowStyle)
			fg_ThrowYamlParseError(_Context, "Flow-style YAML is not allowed in this context", pParse);

		++pParse;

		++_Context.m_nFlowDepth;
		++_Context.m_ObjectArrayParseDepth;
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_nFlowDepth;
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		o_Value.f_SetType(EJsonType_Array);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Flow);

		CMetadataString PendingLeadingComment;
		fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PendingLeadingComment);

		while (*pParse && *pParse != ']')
		{
			if (*pParse == ',')
				fg_ThrowYamlParseError(_Context, "Empty entry in YAML flow sequence", pParse);

			auto &Child = o_Value.f_Insert();

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!PendingLeadingComment.f_IsEmpty())
					Child.f_Yaml().f_SetLeadingComment(fg_Move(PendingLeadingComment));
			}

			fg_ParseYamlNode(Child, pParse, _Context, _Anchors);

			auto pAfterValue = pParse;
			CMetadataString PostComment;
			fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PostComment);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				fg_SetYamlFlowPostComment(Child, pAfterValue, fg_Move(PostComment));

			if (*pParse == ',')
			{
				++pParse;
				fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PendingLeadingComment);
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

		if constexpr (!tf_CParseContext::mc_bAllowFlowStyle)
			fg_ThrowYamlParseError(_Context, "Flow-style YAML is not allowed in this context", pParse);

		++pParse;

		++_Context.m_nFlowDepth;
		++_Context.m_ObjectArrayParseDepth;
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_nFlowDepth;
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		o_Value.f_SetType(EJsonType_Object);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Flow);

		CMetadataString PendingLeadingComment;
		fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PendingLeadingComment);

		while (*pParse && *pParse != '}')
		{
			auto pKeyStart = pParse;
			if (*pParse == '?' && fg_IsYamlSeparation(pParse[1]))
				fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", pParse);

			NStr::CStr Key;
			bool bQuotedKey = false;
			NStr::CStr KeyAnchorName;
			NStr::CStr KeyAliasName;
			NStr::CStr KeyTagHandle;
			NStr::CStr KeyTagSuffix;
			NStr::CStr KeyTagResolved;
			EYamlScalarStyle KeyScalarStyle = EYamlScalarStyle_Plain;

			while (*pParse == '!' || *pParse == '&')
			{
				if (*pParse == '!')
					fg_ParseYamlTag(pParse, _Context, KeyTagHandle, KeyTagSuffix, KeyTagResolved);
				else
				{
					++pParse;
					KeyAnchorName = fg_ParseYamlName(pParse, _Context);
				}

				fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PendingLeadingComment);
			}

			if (*pParse == '\'')
			{
				bQuotedKey = true;
				KeyScalarStyle = EYamlScalarStyle_SingleQuoted;
				fg_ParseYamlSingleQuotedScalar(Key, pParse, _Context);
			}
			else if (*pParse == '"')
			{
				bQuotedKey = true;
				KeyScalarStyle = EYamlScalarStyle_DoubleQuoted;
				fg_ParseYamlDoubleQuotedScalar(Key, pParse, _Context);
			}
			else if (*pParse == '*')
			{
				if (!KeyAnchorName.f_IsEmpty() || !KeyTagResolved.f_IsEmpty())
					fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", pKeyStart);

				++pParse;
				KeyAliasName = fg_ParseYamlName(pParse, _Context);

				auto *pAnchor = fg_FindAnchor(_Anchors, KeyAliasName);

				if (!pAnchor)
					fg_ThrowYamlParseError(_Context, "Unknown YAML alias", pKeyStart);

				if (pAnchor->m_bOpen)
					fg_ThrowYamlParseError(_Context, "cyclic alias not supported", pKeyStart);

				if (!pAnchor->m_Value.f_IsString())
					fg_ThrowYamlParseError(_Context, "YAML mapping key must be a string", pKeyStart);

				Key = pAnchor->m_Value.f_String();
				bQuotedKey = true;
			}
			else
			{
				auto pKeyTextStart = pParse;

				while (*pParse && *pParse != '}' && *pParse != ']' && *pParse != ',' && *pParse != '[' && *pParse != '{')
				{
					if (*pParse == ':' && fg_IsYamlSeparation(pParse[1]))
						break;
					++pParse;
				}

				if (pParse != pKeyTextStart && fg_IsYamlIndicatorBeforePlainScalar(pKeyTextStart, true))
					fg_ThrowYamlParseError(_Context, "This indicator cannot start a YAML plain scalar", pKeyTextStart);

				Key = fg_MakeYamlTrimmedString(pKeyTextStart, pParse);
			}

			fg_ParseYamlFlowWhiteSpaceAndCommentsNoMetadata(pParse);

			if (*pParse != ':' || (!bQuotedKey && !fg_IsYamlSeparation(pParse[1])))
				fg_ThrowYamlParseError(_Context, "Expected ':' after YAML mapping key", pParse);

			if (!KeyTagResolved.f_IsEmpty())
			{
				tf_CValue KeyValue;
				KeyValue = Key;
				fg_ApplyYamlTag(KeyValue, KeyTagResolved, Key);

				if (!KeyValue.f_IsString())
					fg_ThrowYamlParseError(_Context, "YAML mapping key must be a string", pKeyStart);

				Key = KeyValue.f_String();
				bQuotedKey = true;
			}

			if (!KeyAnchorName.f_IsEmpty())
			{
				auto &Anchor = fg_AddAnchor(_Anchors, KeyAnchorName);
				Anchor.m_Value = Key;
				Anchor.m_bOpen = false;
			}

			fg_ValidateYamlMappingKeyString<tf_CValue>(Key, bQuotedKey, _Context, pKeyStart);

			if constexpr (!tf_CParseContext::mc_bAllowDuplicateKeys)
			{
				if (o_Value.f_Object().f_GetMember(Key))
					fg_ThrowYamlParseError(_Context, "Duplicate YAML mapping key", pKeyStart);
			}

			++pParse;

			fg_ParseYamlFlowWhiteSpaceAndCommentsNoMetadata(pParse);

			auto &Entry = o_Value.f_Object().f_CreateMemberEntry(fg_Move(Key));
			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!PendingLeadingComment.f_IsEmpty())
					Entry.f_KeyYaml().f_SetLeadingComment(fg_Move(PendingLeadingComment));

				if (!KeyAnchorName.f_IsEmpty())
					Entry.f_KeyYaml().f_SetAnchor(fg_Move(KeyAnchorName));

				if (!KeyAliasName.f_IsEmpty())
					Entry.f_KeyYaml().f_SetAlias(fg_Move(KeyAliasName));

				if (!KeyTagHandle.f_IsEmpty() || !KeyTagResolved.f_IsEmpty())
					Entry.f_KeyYaml().f_SetTag(fg_Move(KeyTagHandle), fg_Move(KeyTagSuffix), fg_Move(KeyTagResolved));

				Entry.f_KeyYaml().f_SetScalarStyle(KeyScalarStyle);
			}

			{
				if (*pParse == ',' || *pParse == '}')
					Entry.f_Value() = nullptr;
				else
					fg_ParseYamlNode(Entry.f_Value(), pParse, _Context, _Anchors);
			}

			auto pAfterValue = pParse;
			CMetadataString PostComment;
			fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PostComment);
			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				fg_SetYamlFlowPostComment(Entry.f_Value(), pAfterValue, fg_Move(PostComment));

			if (*pParse == ',')
			{
				++pParse;
				fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, PendingLeadingComment);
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

		++pParse;
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlNode(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		bool bSuccessful = false;
		if constexpr (tf_CParseContext::mc_bCustomParse)
			_Context.template f_PreParse<tf_CParseContext>(o_Value, pParse);

		auto CustomParseCleanup = g_OnScopeExitWithException / [&]
			{
				if constexpr (tf_CParseContext::mc_bCustomParse)
				{
					if (bSuccessful)
						_Context.template f_ParseAfterValue<tf_CParseContext>(o_Value, pParse);
					_Context.template f_PostParse<tf_CParseContext>(o_Value, pParse);
				}
			}
		;

		CMetadataString LeadingComment;
		fg_ParseYamlWhiteSpaceAndComments(pParse, _Context, LeadingComment);

		if (_Context.m_nFlowDepth == 0 && fg_AtYamlDocumentMarker(pParse, _Context.m_pStartParse))
		{
			o_Value = nullptr;
			bSuccessful = true;
			return;
		}

		if constexpr (tf_CParseContext::mc_bAllowBlockStyle)
		{
			if (_Context.m_nFlowDepth == 0 && fg_AtYamlLineStart(pParse, _Context.m_pStartParse))
			{
				auto pLine = pParse + fg_GetYamlLineIndent(pParse, _Context);
				bool bHasColonOnLine = fg_YamlLineHasMappingIndicator(pLine);

				bool bPrefixedFlowNode = false;
				bool bPrefixedBlockNode = false;

				if (*pLine == '!' || *pLine == '&')
				{
					auto pAfterProperties = pLine;
					while (*pAfterProperties == '!' || *pAfterProperties == '&')
					{
						if (*pAfterProperties == '!')
						{
							++pAfterProperties;

							if (*pAfterProperties == '<')
							{
								while (*pAfterProperties && *pAfterProperties != '>' && *pAfterProperties != '\r' && *pAfterProperties != '\n')
									++pAfterProperties;

								if (*pAfterProperties == '>')
									++pAfterProperties;
							}
							else
							{
								while (*pAfterProperties && !fg_IsYamlSeparation(*pAfterProperties))
									++pAfterProperties;
							}
						}
						else
						{
							++pAfterProperties;

							while (fg_IsNameChar(*pAfterProperties))
								++pAfterProperties;
						}

						while (*pAfterProperties == ' ' || *pAfterProperties == '\t')
							++pAfterProperties;
					}

					bPrefixedFlowNode = *pAfterProperties == '{' || *pAfterProperties == '[';
					bPrefixedBlockNode = (*pAfterProperties == '-' && fg_IsYamlSeparation(pAfterProperties[1])) || *pAfterProperties == '|' || *pAfterProperties == '>';
				}

				if
				(
					(pLine[0] == '-' && fg_IsYamlSeparation(pLine[1]))
					|| (pLine[0] == '?' && fg_IsYamlSeparation(pLine[1]))
					|| pLine[0] == '|'
					|| pLine[0] == '>'
					|| bPrefixedBlockNode
					|| (*pLine && *pLine != '{' && *pLine != '[' && *pLine != '*' && !bPrefixedFlowNode && bHasColonOnLine)
				)
				{
					fg_ParseYamlBlockNode(o_Value, pParse, _Context, _Anchors, fg_GetYamlLineIndent(pParse, _Context), 0);

					if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					{
						if (!LeadingComment.f_IsEmpty())
							o_Value.f_Yaml().f_SetLeadingComment(fg_Move(LeadingComment));
					}

					bSuccessful = true;
					return;
				}
			}
		}
		else
		{
			if (_Context.m_nFlowDepth == 0 && fg_AtYamlLineStart(pParse, _Context.m_pStartParse))
			{
				auto pLine = pParse + fg_GetYamlLineIndent(pParse, _Context);
				if (*pLine == '|' || *pLine == '>')
					fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pParse);

				if (*pLine && *pLine != '{' && *pLine != '[' && *pLine != '!' && *pLine != '&')
				{
					bool bBlockIndicator = (*pLine == '-' || *pLine == '?') && fg_IsYamlSeparation(pLine[1]);
					if (bBlockIndicator || fg_YamlLineHasMappingIndicator(pLine))
						fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pParse);
				}
			}
		}

		NStr::CStr AnchorName;
		NStr::CStr TagHandle;
		NStr::CStr TagSuffix;
		NStr::CStr TagResolved;
		NStr::CStr RawScalar;
		EYamlScalarStyle RecordedScalarStyle = EYamlScalarStyle_Unspecified;
		uch8 const *pPropertyWhitespaceStart = nullptr;

		while (*pParse == '!' || *pParse == '&')
		{
			if (*pParse == '!')
				fg_ParseYamlTag(pParse, _Context, TagHandle, TagSuffix, TagResolved);
			else
			{
				++pParse;
				AnchorName = fg_ParseYamlName(pParse, _Context);
			}

			pPropertyWhitespaceStart = pParse;
			while (*pParse == ' ' || *pParse == '\t')
				++pParse;
		}

		if (*pParse == '*')
		{
			if (!AnchorName.f_IsEmpty() || !TagResolved.f_IsEmpty())
				fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", pParse);

			++pParse;
			auto AliasName = fg_ParseYamlName(pParse, _Context);
			auto *pAnchor = fg_FindAnchor(_Anchors, AliasName);

			if (!pAnchor)
				fg_ThrowYamlParseError(_Context, "Unknown YAML alias", pParse);

			if (pAnchor->m_bOpen)
				fg_ThrowYamlParseError(_Context, "cyclic alias not supported", pParse);

			o_Value = pAnchor->m_Value;

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				o_Value.f_Yaml().f_ResetYamlMetadata();
				o_Value.f_Yaml().f_SetAlias(fg_Move(AliasName));

				if (!LeadingComment.f_IsEmpty())
					o_Value.f_Yaml().f_SetLeadingComment(fg_Move(LeadingComment));
			}

			bSuccessful = true;
			return;
		}

		bool bCloseAnchor = false;
		umint iAnchor = 0;
		if (!AnchorName.f_IsEmpty())
		{
			iAnchor = _Anchors.f_GetLen();
			fg_AddAnchor(_Anchors, AnchorName);
			bCloseAnchor = true;
		}

		auto CloseAnchor = g_OnScopeExit / [&]
			{
				if (bCloseAnchor)
				{
					auto &Anchor = _Anchors[iAnchor];
					Anchor.m_Value = o_Value;
					Anchor.m_bOpen = false;
				}
			}
		;

		CMetadataString PropertyLineComment;

		auto fParseAfterPropertiesLine = [&]() inline_never -> bool
			{
				while (*pParse == '\r' || *pParse == '\n' || *pParse == '#')
				{
					auto pLineEnd = pParse;
					if (*pParse == '#' && pPropertyWhitespaceStart)
						pParse = pPropertyWhitespaceStart;
					fg_ConsumeYamlLineEnd(pParse, _Context, PropertyLineComment);
					pPropertyWhitespaceStart = nullptr;

					CMetadataString ContentLeadingComment;
					auto pContent = pParse;
					if (_Context.m_nFlowDepth > 0)
						fg_ParseYamlWhiteSpaceAndComments(pContent, _Context, ContentLeadingComment);
					else
						fg_SkipYamlBlockBlankLines(pContent, _Context, ContentLeadingComment);

					auto pContentLine = *pContent && _Context.m_nFlowDepth == 0 ? pContent + fg_GetYamlLineIndent(pContent, _Context) : pContent;

					bool bEmpty = _Context.m_nFlowDepth == 0 && (!*pContentLine || fg_AtYamlDocumentMarker(pContent, _Context.m_pStartParse));

					// Properties on the next line can belong to the first key of a block mapping.
					if (!bEmpty && (*pContentLine == '!' || *pContentLine == '&') && (_Context.m_nFlowDepth > 0 || !fg_YamlLineHasMappingIndicator(pContentLine)))
					{
						pParse = pContentLine;

						uch8 const *pWhitespaceStart = nullptr;
						fg_ParseYamlContentLineProperties(pParse, _Context, AnchorName, TagHandle, TagSuffix, TagResolved, pWhitespaceStart);
						pPropertyWhitespaceStart = pWhitespaceStart;

						if (!bCloseAnchor && !AnchorName.f_IsEmpty())
						{
							iAnchor = _Anchors.f_GetLen();
							fg_AddAnchor(_Anchors, AnchorName);
							bCloseAnchor = true;
						}

						if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
							LeadingComment += ContentLeadingComment;

						if (*pParse == '*')
							fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", pParse);

						continue;
					}

					// An alias can be the first key of the mapping that carries these properties.
					bool bAliasStartsBlockMapping = _Context.m_nFlowDepth == 0 && fg_YamlLineHasMappingIndicator(pContentLine);
					if (!bEmpty && *pContentLine == '*' && (!AnchorName.f_IsEmpty() || !TagResolved.f_IsEmpty()) && !bAliasStartsBlockMapping)
						fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", pContentLine);

					bool bFlowContent = !bEmpty && (*pContentLine == '{' || *pContentLine == '[' || fg_IsYamlScalarContentLine(pContentLine));

					// Keep the original scalar text for tag resolution. Inside a flow collection the line break only separates tokens.
					if (_Context.m_nFlowDepth > 0 || (bFlowContent && (!tf_CParseContext::mc_bAllowBlockStyle || (!TagResolved.f_IsEmpty() && *pContentLine != '{' && *pContentLine != '['))))
					{
						pParse = pContentLine;

						if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
							LeadingComment += ContentLeadingComment;

						break;
					}
					else
					{
						if (bEmpty)
							o_Value = nullptr;
						else if constexpr (tf_CParseContext::mc_bAllowBlockStyle)
							fg_ParseYamlBlockNode(o_Value, pParse, _Context, _Anchors, fg_GetYamlLineIndent(pParse, _Context), 0);
						else
							fg_ThrowYamlParseError(_Context, "Cannot parse this YAML node in flow-only mode", pLineEnd);

						if (o_Value.f_IsString())
							RawScalar = o_Value.f_String();
						fg_ApplyYamlTag(o_Value, TagResolved, RawScalar);

						if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
						{
							if (!AnchorName.f_IsEmpty())
								o_Value.f_Yaml().f_SetAnchor(fg_Move(AnchorName));

							if (!TagHandle.f_IsEmpty() || !TagResolved.f_IsEmpty())
								o_Value.f_Yaml().f_SetTag(fg_Move(TagHandle), fg_Move(TagSuffix), fg_Move(TagResolved));

							if (!LeadingComment.f_IsEmpty())
								o_Value.f_Yaml().f_SetLeadingComment(fg_Move(LeadingComment));

							if (!PropertyLineComment.f_IsEmpty())
								fg_PrependYamlValueLineComment<tf_CValue, tf_CParseContext>(o_Value, fg_Move(PropertyLineComment));
						}

						return true;
					}
				}

				return false;
			}
		;

		if ((*pParse == '\r' || *pParse == '\n' || *pParse == '#') && fParseAfterPropertiesLine())
		{
			bSuccessful = true;
			return;
		}

		if (*pParse == '{')
			fg_ParseYamlFlowMapping(o_Value, pParse, _Context, _Anchors);
		else if (*pParse == '[')
			fg_ParseYamlFlowSequence(o_Value, pParse, _Context, _Anchors);
		else if (_Context.m_nFlowDepth == 0 && (*pParse == '|' || *pParse == '>'))
		{
			if constexpr (tf_CParseContext::mc_bAllowBlockStyle)
				fg_ParseYamlInlineOrNestedBlockValue(o_Value, pParse, _Context, _Anchors, 0);
			else
				fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pParse);

			if (o_Value.f_IsString())
				RawScalar = o_Value.f_String();
		}
		else if (*pParse == '\'')
		{
			NStr::CStr String;
			fg_ParseYamlSingleQuotedScalar(String, pParse, _Context);

			if (!TagResolved.f_IsEmpty())
				RawScalar = String;
			o_Value = fg_Move(String);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				RecordedScalarStyle = EYamlScalarStyle_SingleQuoted;
				o_Value.f_Yaml().f_SetScalarStyle(RecordedScalarStyle);
			}
		}
		else if (*pParse == '"')
		{
			NStr::CStr String;
			fg_ParseYamlDoubleQuotedScalar(String, pParse, _Context);

			if (!TagResolved.f_IsEmpty())
				RawScalar = String;
			o_Value = fg_Move(String);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				RecordedScalarStyle = EYamlScalarStyle_DoubleQuoted;
				o_Value.f_Yaml().f_SetScalarStyle(RecordedScalarStyle);
			}
		}
		else
		{
			NStr::CStr Token;
			auto pTokenStart = pParse;
			bool bNeedsFoldedScalar = false;

			// Commas and brackets inside a root plain scalar are literal even in flow-only mode.
			bool bInFlowCollection = _Context.m_nFlowDepth > 0;

			if (fg_IsYamlIndicatorBeforePlainScalar(pParse, bInFlowCollection))
				fg_ThrowYamlParseError(_Context, "Unsupported YAML indicator at this position", pParse);

			auto fIsFlowEnd = [bInFlowCollection](uch8 _Character)
				{
					return bInFlowCollection && (_Character == ',' || _Character == ']' || _Character == '}');
				}
			;

			auto const &PlainStops = bInFlowCollection ? gc_YamlFlowPlainStops : gc_YamlBlockPlainStops;

			while (true)
			{
				while (!PlainStops.m_rContains[*pParse])
					++pParse;

				if (!*pParse || fIsFlowEnd(*pParse))
					break;

				if (*pParse == '\r' || *pParse == '\n')
				{
					bNeedsFoldedScalar = true;
					break;
				}

				if (*pParse == '#' && (pParse == pTokenStart || pParse[-1] == ' ' || pParse[-1] == '\t'))
					break;

				if (bInFlowCollection && (*pParse == '[' || *pParse == '{'))
					fg_ThrowYamlParseError(_Context, "YAML flow plain scalar cannot contain a flow indicator", pParse);

				if (*pParse == ':' && fg_IsYamlSeparation(pParse[1]))
					fg_ThrowYamlParseError(_Context, "YAML flow plain scalar cannot contain a mapping separator", pParse);

				++pParse;
			}

			if (!bNeedsFoldedScalar)
			{
				auto TokenPtr = fg_MakeYamlTrimmedStringPtr(pTokenStart, pParse);
				if (TokenPtr.f_IsEmpty())
				{
					o_Value = nullptr;
					if (!TagResolved.f_IsEmpty())
						RawScalar = TokenPtr;
					goto l_ParsedValue;
				}

				if (!TagResolved.f_IsEmpty())
				{
					Token = TokenPtr;
					RawScalar = Token;
					o_Value = Token;
				}
				else
					fg_SetYamlPlainScalar(o_Value, TokenPtr);

				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					RecordedScalarStyle = EYamlScalarStyle_Plain;
					o_Value.f_Yaml().f_SetScalarStyle(RecordedScalarStyle);
				}

				goto l_ParsedValue;
			}
			else
			{
				pParse = pTokenStart;
				NStr::CStr::CAppender Appender(Token);
				bool bHasTokenOutput = false;
				ch8 LastTokenChar = 0;

				auto fAppendTokenRange = [&](uch8 const *_pStart, uch8 const *_pEnd)
					{
						if (_pStart == _pEnd)
							return;

						Appender.f_AddString(reinterpret_cast<ch8 const *>(_pStart), _pEnd - _pStart);
						bHasTokenOutput = true;
						LastTokenChar = ch8(_pEnd[-1]);
					}
				;

				auto fAppendTokenChar = [&](uch8 _Character)
					{
						Appender += _Character;
						bHasTokenOutput = true;
						LastTokenChar = ch8(_Character);
					}
				;

				while (*pParse && !fIsFlowEnd(*pParse))
				{
					auto pRangeStart = pParse;
					while (!PlainStops.m_rContains[*pParse])
						++pParse;

					auto pRangeEnd = pParse;
					if (*pParse == '\r' || *pParse == '\n')
					{
						while (pRangeEnd > pRangeStart && (pRangeEnd[-1] == ' ' || pRangeEnd[-1] == '\t'))
							--pRangeEnd;
					}

					fAppendTokenRange(pRangeStart, pRangeEnd);

					if (!*pParse || fIsFlowEnd(*pParse))
						break;

					if (*pParse == '\r' || *pParse == '\n')
					{
						auto pNextLine = pParse;
						umint nNextIndent = 0;
						umint nEmptyLines = fg_SkipYamlLineBreakAndEmptyLines(pNextLine, nNextIndent);

						if (fg_IsYamlDocumentMarker(pNextLine, '-') || fg_IsYamlDocumentMarker(pNextLine, '.'))
							break;

						auto pContent = pNextLine + nNextIndent;
						while (*pContent == ' ' || *pContent == '\t')
							++pContent;

						if (!*pContent || *pContent == '#' || fIsFlowEnd(*pContent))
							break;

						if (bHasTokenOutput)
						{
							if (nEmptyLines == 0 && LastTokenChar != ' ')
								fAppendTokenChar(' ');

							for (umint iEmptyLine = 0; iEmptyLine < nEmptyLines; ++iEmptyLine)
								fAppendTokenChar('\n');
						}

						pParse = pContent;

						continue;
					}

					if (*pParse == '#' && (pParse == pTokenStart || pParse[-1] == ' ' || pParse[-1] == '\t'))
						break;

					if (bInFlowCollection && (*pParse == '[' || *pParse == '{'))
						fg_ThrowYamlParseError(_Context, "YAML flow plain scalar cannot contain a flow indicator", pParse);

					if (*pParse == ':' && fg_IsYamlSeparation(pParse[1]))
						fg_ThrowYamlParseError(_Context, "YAML flow plain scalar cannot contain a mapping separator", pParse);

					fAppendTokenChar(*pParse++);
				}
			}

			if (bNeedsFoldedScalar)
				Token = Token.f_Trim();

			if (Token.f_IsEmpty())
			{
				o_Value = nullptr;

				if (!TagResolved.f_IsEmpty())
					RawScalar = Token;

				goto l_ParsedValue;
			}

			if (!TagResolved.f_IsEmpty())
				RawScalar = Token;

			if (!TagResolved.f_IsEmpty())
				o_Value = Token;
			else
				fg_SetYamlPlainScalar(o_Value, Token);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				RecordedScalarStyle = EYamlScalarStyle_Plain;
				o_Value.f_Yaml().f_SetScalarStyle(RecordedScalarStyle);
			}
		}

	l_ParsedValue:
		fg_ApplyYamlTag(o_Value, TagResolved, RawScalar);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (!AnchorName.f_IsEmpty())
				o_Value.f_Yaml().f_SetAnchor(fg_Move(AnchorName));

			if (RecordedScalarStyle != EYamlScalarStyle_Unspecified)
				o_Value.f_Yaml().f_SetScalarStyle(RecordedScalarStyle);

			if (!TagHandle.f_IsEmpty() || !TagResolved.f_IsEmpty())
				o_Value.f_Yaml().f_SetTag(fg_Move(TagHandle), fg_Move(TagSuffix), fg_Move(TagResolved));

			if (!LeadingComment.f_IsEmpty())
				o_Value.f_Yaml().f_SetLeadingComment(fg_Move(LeadingComment));

			if (!PropertyLineComment.f_IsEmpty())
				fg_PrependYamlValueLineComment<tf_CValue, tf_CParseContext>(o_Value, fg_Move(PropertyLineComment));
		}

		bSuccessful = true;
	}
}
