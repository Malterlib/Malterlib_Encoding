// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename tf_CParseContext>
	inline_always umint fg_GetYamlLineIndent(uch8 const *_pParse, tf_CParseContext &_Context)
	{
		umint nIndent = 0;
		while (_pParse[nIndent] == ' ')
			++nIndent;

		// Tabs on blank or comment-only lines do not set the indentation of the next node.
		if (_pParse[nIndent] == '\t')
		{
			auto pContent = _pParse + nIndent;
			while (*pContent == ' ' || *pContent == '\t')
				++pContent;

			if (*pContent && *pContent != '\r' && *pContent != '\n' && *pContent != '#')
				fg_ThrowYamlParseError(_Context, "Tabs are not allowed in YAML block indentation", _pParse + nIndent);
		}

		return nIndent;
	}

	// A document marker must start in column zero even if the caller has already skipped indentation.
	inline bool fg_AtYamlDocumentMarker(uch8 const *_pParse, uch8 const *_pStart)
	{
		return fg_AtYamlLineStart(_pParse, _pStart) && (fg_IsYamlDocumentMarker(_pParse, '-') || fg_IsYamlDocumentMarker(_pParse, '.'));
	}

	inline uch8 const *fg_SkipYamlProperties(uch8 const *_pNode)
	{
		while (*_pNode == '!' || *_pNode == '&')
		{
			while (!fg_IsYamlSeparation(*_pNode))
				++_pNode;

			while (*_pNode == ' ' || *_pNode == '\t')
				++_pNode;
		}

		return _pNode;
	}

	// Look for a block mapping separator before any comment. Flow collection keys need separate lookahead to skip nested delimiters.
	inline bool fg_YamlLineHasMappingIndicator(uch8 const *_pLine)
	{
		auto pLineScan = fg_SkipYamlProperties(_pLine);

		// A quote inside a plain key is literal, as in it's: x.
		if (*pLineScan == '\'' || *pLineScan == '"')
			return fg_YamlQuotedScalarStartsCompactMapping(pLineScan, *pLineScan);

		if (*pLineScan == '[' || *pLineScan == '{')
			return false;

		// A colon next to an alias belongs to its name.
		if (*pLineScan == '*')
		{
			while (!fg_IsYamlSeparation(*pLineScan))
				++pLineScan;
		}

		for (auto pKeyStart = pLineScan;; ++pLineScan)
		{
			while (!gc_YamlBlockPlainStops.m_rContains[*pLineScan])
				++pLineScan;

			if (!*pLineScan || *pLineScan == '\r' || *pLineScan == '\n')
				return false;

			if (*pLineScan == '#' && (pLineScan == pKeyStart || pLineScan[-1] == ' ' || pLineScan[-1] == '\t'))
				return false;

			if (*pLineScan == ':' && fg_IsYamlSeparation(pLineScan[1]))
				return true;
		}
	}

	inline bool fg_YamlLineHasFlowKey(uch8 const *_pLine)
	{
		auto pLineScan = fg_SkipYamlProperties(_pLine);
		if (*pLineScan != '[' && *pLineScan != '{')
			return false;

		umint nDepth = 0;
		do
		{
			switch (*pLineScan)
			{
			case 0:
			case '\r':
			case '\n':
				return false;
			case '[':
			case '{':
				++nDepth;
				break;
			case ']':
			case '}':
				--nDepth;
				break;
			case '\'':
			case '"':
				// A quote inside a plain scalar is literal.
				if (fg_IsYamlSeparation(pLineScan[-1]) || gc_YamlFlowIndicators.m_rContains[pLineScan[-1]] || pLineScan[-1] == ':')
				{
					auto Quote = *pLineScan++;
					while (*pLineScan != Quote || (Quote == '\'' && pLineScan[1] == '\''))
					{
						if (*pLineScan == Quote || (Quote == '"' && *pLineScan == '\\'))
							++pLineScan;

						if (!*pLineScan || *pLineScan == '\r' || *pLineScan == '\n')
							return false;

						++pLineScan;
					}
				}
				break;
			default: break;
			}

			++pLineScan;
		}
		while (nDepth);

		while (*pLineScan == ' ' || *pLineScan == '\t')
			++pLineScan;

		return *pLineScan == ':' && fg_IsYamlSeparation(pLineScan[1]);
	}

	// Properties at the start of this line can belong to a key even when the enclosing mapping already has properties.
	inline bool fg_YamlLineHasKeyProperties(uch8 const *_pLine)
	{
		return fg_YamlLineHasMappingIndicator(_pLine) || fg_YamlLineHasFlowKey(_pLine);
	}

	inline bool fg_YamlLineStartsBlockCollection(uch8 const *_pLine)
	{
		return ((*_pLine == '-' || *_pLine == '?') && fg_IsYamlSeparation(_pLine[1])) || fg_YamlLineHasMappingIndicator(_pLine);
	}

	// Return true if a tab follows the indentation. Tabs can separate a scalar or flow collection from the indentation,
	// but a block collection must be indented entirely with spaces.
	template <typename tf_CParseContext>
	bool fg_SkipYamlTabsAfterIndent(uch8 const * &o_pContent, tf_CParseContext &_Context)
	{
		if (*o_pContent != '\t')
			return false;

		auto pTab = o_pContent;
		while (*o_pContent == ' ' || *o_pContent == '\t')
			++o_pContent;

		if (fg_YamlLineStartsBlockCollection(o_pContent))
			fg_ThrowYamlParseError(_Context, "Tabs are not allowed in YAML block indentation", pTab);

		return true;
	}

	// A comma or closing bracket in a flow collection can follow an empty node.
	// The indicators '-', '?' and ':' can start plain text when the next character is also part of the scalar.
	inline_always bool fg_IsYamlIndicatorBeforePlainScalar(uch8 const *_pParse, bool _bInFlowCollection)
	{
		switch (*_pParse)
		{
		case ',':
		case ']':
		case '}':
			return !_bInFlowCollection;
		case '|':
		case '>':
		case '%':
		case '@':
		case '`':
		case '#':
			return true;
		case '-':
		case '?':
		case ':':
			return fg_IsYamlSeparation(_pParse[1]) || (_bInFlowCollection && gc_YamlFlowIndicators.m_rContains[_pParse[1]]);
		default: return false;
		}
	}

	// Accumulate properties one line at a time. Existing output values count toward the limit of one tag and one anchor per node.
	// o_pWhitespaceStart points just past the last property, before any spaces that belong to a line comment.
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
	{
		while (*o_pParse == '!' || *o_pParse == '&')
		{
			if (*o_pParse == '!')
			{
				if (!o_TagResolved.f_IsEmpty())
					fg_ThrowYamlParseError(_Context, "A YAML node can have only one tag", o_pParse);

				if constexpr (NTraits::cIsSame<tf_CTagString, NStr::CStr>)
					fg_ParseYamlTag(o_pParse, _Context, o_TagHandle, o_TagSuffix, o_TagResolved);
				else
				{
					NStr::CStr ScratchHandle;
					NStr::CStr ScratchSuffix;
					fg_ParseYamlTag(o_pParse, _Context, ScratchHandle, ScratchSuffix, o_TagResolved);
				}
			}
			else
			{
				if (!o_AnchorName.f_IsEmpty())
					fg_ThrowYamlParseError(_Context, "A YAML node can have only one anchor", o_pParse);

				++o_pParse;
				o_AnchorName = fg_ParseYamlAnchorName(o_pParse, _Context);
			}

			o_pWhitespaceStart = o_pParse;
			while (*o_pParse == ' ' || *o_pParse == '\t')
				++o_pParse;
		}
	}

	// Return the start of the leading comments, after any comments already assigned to the previous node.
	template <typename tf_CParseContext, typename tf_CLeadingComment, typename tf_CTrailingComment>
	auto fg_SkipYamlBlockBlankLines
		(
			uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, tf_CLeadingComment &o_LeadingComment
			, umint _MinCommentIndent
			, tf_CTrailingComment &o_TrailingCommentBeforeBlank
		)
		-> uch8 const *
	{
		auto pParse = o_pParse;
		auto pLeading = pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		while (*pParse)
		{
			auto pRawLine = pParse;
			auto pLine = pParse;
			while (*pLine == ' ')
				++pLine;

			auto nIndent = umint(pLine - pParse);

			while (*pLine == ' ' || *pLine == '\t')
				++pLine;

			if (*pLine == '#')
			{
				if (nIndent < _MinCommentIndent)
					break;

				while (*pLine && *pLine != '\r' && *pLine != '\n')
					++pLine;

				if constexpr (!NTraits::cIsSame<tf_CLeadingComment, CEmpty>)
				{
					NStr::CStr::CAppender Appender(o_LeadingComment);
					Appender.f_AddString(reinterpret_cast<ch8 const *>(pRawLine), pLine - pRawLine);
					Appender += '\n';
				}

				pParse = pLine;
				NStr::fg_ParseEndOfLine(pParse);

				continue;
			}

			if (*pLine == '\r' || *pLine == '\n')
			{
				if constexpr (!NTraits::cIsSame<tf_CLeadingComment, CEmpty> && !NTraits::cIsSame<tf_CTrailingComment, CEmpty>)
				{
					if (!o_LeadingComment.f_IsEmpty())
					{
						o_TrailingCommentBeforeBlank += o_LeadingComment;
						o_LeadingComment = {};
					}
				}

				if constexpr (!NTraits::cIsSame<tf_CTrailingComment, CEmpty>)
				{
					if (!o_TrailingCommentBeforeBlank.f_IsEmpty())
						o_TrailingCommentBeforeBlank += '\n';
					else if constexpr (!NTraits::cIsSame<tf_CLeadingComment, CEmpty>)
						o_LeadingComment += '\n';
				}
				else if constexpr (!NTraits::cIsSame<tf_CLeadingComment, CEmpty>)
					o_LeadingComment += '\n';

				if (*pLine == '\r' && pLine[1] == '\n')
					pLine += 2;
				else
					++pLine;

				if constexpr (!NTraits::cIsSame<tf_CTrailingComment, CEmpty>)
				{
					if (!o_TrailingCommentBeforeBlank.f_IsEmpty())
						pLeading = pLine;
				}

				pParse = pLine;

				continue;
			}

			if (!*pLine)
				pParse = pLine;

			break;
		}

		return pLeading;
	}

	// Consume less-indented comments here only if the next content line has _Indent leading spaces.
	// A sequence and its enclosing mapping can share that indentation.
	template <typename tf_CParseContext, typename tf_CLeadingComment, typename tf_CTrailingComment>
	inline_always auto fg_SkipYamlBlockEntryBlankLines
		(
			uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, tf_CLeadingComment &o_LeadingComment
			, umint _Indent
			, tf_CTrailingComment &o_TrailingCommentBeforeBlank
		)
		-> uch8 const *
	{
		auto pContent = o_pParse;
		while (*pContent == ' ')
			++pContent;

		if (!fg_IsYamlSeparation(*pContent) && *pContent != '#')
			return o_pParse;

		auto pLeading = fg_SkipYamlBlockBlankLines(o_pParse, _Context, o_LeadingComment, _Indent, o_TrailingCommentBeforeBlank);

		auto pComment = o_pParse;
		while (*pComment == ' ' || *pComment == '\t')
			++pComment;

		if (*pComment != '#')
			return pLeading;

		auto pNextEntry = o_pParse;
		CEmpty NoComment;
		fg_SkipYamlBlockBlankLines(pNextEntry, _Context, NoComment, 0, NoComment);

		umint nNextIndent = 0;
		while (pNextEntry[nNextIndent] == ' ')
			++nNextIndent;

		if (!*pNextEntry || nNextIndent != _Indent)
			return pLeading;

		auto pComments = o_pParse;
		auto pRemainingLeading = fg_SkipYamlBlockBlankLines(o_pParse, _Context, o_LeadingComment, 0, o_TrailingCommentBeforeBlank);

		return pRemainingLeading == pComments ? pLeading : pRemainingLeading;
	}

	template <typename tf_CParseContext, typename tf_CLeadingComment>
	void fg_SkipYamlBlockBlankLines(uch8 const * &o_pParse, tf_CParseContext &_Context, tf_CLeadingComment &o_LeadingComment, umint _MinCommentIndent = 0)
	{
		CEmpty TrailingCommentBeforeBlank;
		fg_SkipYamlBlockBlankLines(o_pParse, _Context, o_LeadingComment, _MinCommentIndent, TrailingCommentBeforeBlank);
	}

	template <typename tf_CParseContext>
	void fg_SkipYamlBlockBlankLines(uch8 const * &o_pParse, tf_CParseContext &_Context, umint _MinCommentIndent = 0)
	{
		CEmpty LeadingComment;
		CEmpty TrailingCommentBeforeBlank;
		fg_SkipYamlBlockBlankLines(o_pParse, _Context, LeadingComment, _MinCommentIndent, TrailingCommentBeforeBlank);
	}

	template <typename tf_CParseContext, typename tf_CLineComment>
	void fg_ConsumeYamlLineEnd(uch8 const * &o_pParse, tf_CParseContext &_Context, tf_CLineComment &o_LineComment)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		auto pRawComment = pParse > _Context.m_pStartParse && (*pParse == '#') && (pParse[-1] == ' ' || pParse[-1] == '\t') ? pParse - 1 : pParse;

		while (*pParse == ' ' || *pParse == '\t')
			++pParse;

		if (fg_IsYamlCommentStart(pParse, _Context.m_pStartParse))
		{
			while (*pParse && *pParse != '\n' && *pParse != '\r')
				++pParse;

			if constexpr (!NTraits::cIsSame<tf_CLineComment, CEmpty>)
			{
				NStr::CStr::CAppender Appender(o_LineComment);
				Appender.f_AddString(reinterpret_cast<ch8 const *>(pRawComment), pParse - pRawComment);
			}
		}

		if (*pParse && *pParse != '\r' && *pParse != '\n')
			fg_ThrowYamlParseError(_Context, "Unexpected character after YAML node", pParse);

		NStr::fg_ParseEndOfLine(pParse);
	}

	template <typename tf_CParseContext>
	void fg_ConsumeYamlLineEnd(uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		CEmpty LineComment;
		fg_ConsumeYamlLineEnd(o_pParse, _Context, LineComment);
	}

	// Skip comments, blank lines, end markers and line-initial byte order marks before a document.
	// Reset the input origin after each mark so the next byte starts a line and the mark does not count toward error locations.
	template <typename tf_CParseContext, typename tf_CComments>
	void fg_SkipYamlDocumentPrefix(uch8 const * &o_pParse, tf_CParseContext &_Context, tf_CComments &o_Comments)
	{
		while (true)
		{
			fg_SkipYamlSeparation<false>(o_pParse, _Context, o_Comments);

			if (!fg_AtYamlLineStart(o_pParse, _Context.m_pStartParse))
				return;

			if (fg_IsYamlByteOrderMark(o_pParse))
			{
				fg_CheckYamlUnprintable(_Context, o_pParse);

				auto Location = _Context.template f_GetLocation<tf_CParseContext>(o_pParse);
				_Context.m_StartLine = Location.m_Line - 1;
				_Context.m_StartColumn = Location.m_Column - 1;
				_Context.m_StartCharacter = Location.m_Character;

				o_pParse += 3;
				_Context.m_pStartParse = o_pParse;
				fg_FindNextYamlUnprintable(_Context, o_pParse);
			}
			else if (fg_IsYamlDocumentMarker(o_pParse, '.'))
			{
				o_pParse += 3;

				tf_CComments MarkerComment;
				fg_ConsumeYamlLineEnd(o_pParse, _Context, MarkerComment);
				if constexpr (!NTraits::cIsSame<tf_CComments, CEmpty>)
				{
					if (!MarkerComment.f_IsEmpty())
						o_Comments += MarkerComment.f_TrimLeft() + "\n";
				}
			}
			else
				return;
		}
	}

	inline void fg_NormalizeYamlLineCommentForStorage(NStr::CStr &o_Comment)
	{
		NStr::fg_StrTrimRight(o_Comment, "\r\n");
	}

	template <typename tf_CParseContext, typename tf_CLineComment>
	auto fg_ParseYamlBlockScalar
		(
			uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, smint _ParentIndent
			, bool _bFolded
			, uch8 &o_ChompIndicator
			, smint &o_BlockIndentHint
			, tf_CLineComment &o_LineComment
		)
		-> NStr::CStr
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		++pParse;
		o_ChompIndicator = 0;
		o_BlockIndentHint = -1;
		while (true)
		{
			if (!o_ChompIndicator && (*pParse == '+' || *pParse == '-'))
				o_ChompIndicator = *pParse++;
			else if (o_BlockIndentHint < 0 && *pParse >= '1' && *pParse <= '9')
				o_BlockIndentHint = *pParse++ - '0';
			else
				break;
		}

		if (!fg_IsYamlSeparation(*pParse))
			fg_ThrowYamlParseError(_Context, "Invalid YAML block scalar header", pParse);

		fg_ConsumeYamlLineEnd(pParse, _Context, o_LineComment);

		// A root scalar can start in column zero, where a document marker still ends it.
		auto fIsDocumentMarkerLine = [&](uch8 const *_pLine)
			{
				return fg_IsYamlDocumentMarker(_pLine, '-') || fg_IsYamlDocumentMarker(_pLine, '.');
			}
		;

		// The first nonempty line sets the inferred indentation. Leading blank lines cannot be indented further.
		umint ChildIndent = TCLimitsInt<umint>::mc_Max;
		if (o_BlockIndentHint >= 0)
			ChildIndent = umint(_ParentIndent + o_BlockIndentHint);
		else
		{
			umint nMaxEmptyIndent = 0;
			for (auto pScan = pParse; *pScan;)
			{
				umint nIndent = 0;
				while (pScan[nIndent] == ' ')
					++nIndent;

				auto pLine = pScan + nIndent;
				if (*pLine && *pLine != '\r' && *pLine != '\n')
				{
					if (smint(nIndent) > _ParentIndent && !(nIndent == 0 && fIsDocumentMarkerLine(pLine)))
					{
						if (nMaxEmptyIndent > nIndent)
							fg_ThrowYamlParseError(_Context, "Leading blank line is indented more than the first line of YAML scalar content", pLine);

						ChildIndent = nIndent;
					}

					break;
				}

				nMaxEmptyIndent = fg_Max(nMaxEmptyIndent, nIndent);
				pScan = pLine;
				NStr::fg_ParseEndOfLine(pScan);
			}
		}

		NStr::CStr Return;
		{
			NStr::CStr::CAppender Appender(Return);

			auto fAddLineBreaks = [&](umint _nLineBreaks)
				{
					for (umint iLineBreak = 0; iLineBreak < _nLineBreaks; ++iLineBreak)
						Appender += '\n';
				}
			;

			// Delay each line break until the next line determines folding or the chomp indicator determines the ending.
			umint nEmptyLines = 0;
			bool bHasContent = false;
			bool bPreviousKeepsLineBreak = false;

			while (*pParse)
			{
				umint nIndent = 0;
				while (nIndent < ChildIndent && pParse[nIndent] == ' ')
					++nIndent;

				auto pLine = pParse + nIndent;
				if (!*pLine || *pLine == '\r' || *pLine == '\n')
				{
					++nEmptyLines; // Count a final line of spaces even without a terminating line break.
					pParse = pLine;
					NStr::fg_ParseEndOfLine(pParse);

					continue;
				}

				if (nIndent < ChildIndent)
				{
					while (*pLine == ' ' || *pLine == '\t')
						++pLine;

					if (*pLine == '\r' || *pLine == '\n')
						fg_ThrowYamlParseError(_Context, "Tabs are not allowed in YAML block indentation", pParse + nIndent);

					break;
				}

				if (nIndent == 0 && fIsDocumentMarkerLine(pLine))
					break;

				auto pLineStart = pLine;
				while (*pLine && *pLine != '\r' && *pLine != '\n')
					++pLine;

				// Extra indentation on either side preserves the break even in folded style.
				bool bKeepsLineBreak = !_bFolded || *pLineStart == ' ' || *pLineStart == '\t';
				if (!bHasContent)
					fAddLineBreaks(nEmptyLines);
				else if (bKeepsLineBreak || bPreviousKeepsLineBreak)
					fAddLineBreaks(nEmptyLines + 1);
				else if (nEmptyLines == 0)
					Appender += ' ';
				else
					fAddLineBreaks(nEmptyLines);

				Appender.f_AddString(reinterpret_cast<ch8 const *>(pLineStart), pLine - pLineStart);

				nEmptyLines = 0;
				bHasContent = true;
				bPreviousKeepsLineBreak = bKeepsLineBreak;

				pParse = pLine;
				NStr::fg_ParseEndOfLine(pParse);
			}

			if (o_ChompIndicator == '+')
				fAddLineBreaks(nEmptyLines + (bHasContent ? 1 : 0));
			else if (o_ChompIndicator != '-' && bHasContent)
				Appender += '\n';
		}

		return Return;
	}

	template <typename tf_CValue, typename tf_CParseContext>
	auto fg_ParseYamlBlockNode
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, umint _ParentIndent
			, bool _bStandaloneNode = true
			, EYamlBlockValue _ValueKind = EYamlBlockValue::mc_Entry
		)
		-> void
	;

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlBlockSequence(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, umint _Indent, bool _bCompact = false);

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlBlockMapping(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, umint _Indent, bool _bCompact = false);

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_SetYamlValueLeadingComment(tf_CValue &o_Value, NStr::CStr &&_Comment)
	{
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetLeadingComment(fg_Move(_Comment));
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_SetYamlValueTrailingComment(tf_CValue &o_Value, NStr::CStr &&_Comment)
	{
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			NStr::CStr Comment = fg_Move(_Comment);
			if (!o_Value.f_Yaml().f_TrailingComment().f_IsEmpty())
				Comment = o_Value.f_Yaml().f_TrailingComment() + Comment;

			o_Value.f_Yaml().f_SetTrailingComment(fg_Move(Comment));
		}
	}

	template <typename tf_CObjectEntry, typename tf_CParseContext>
	void fg_SetYamlKeyLeadingComment(tf_CObjectEntry &o_Entry, NStr::CStr &&_Comment)
	{
		if constexpr (tf_CParseContext::mc_bRecordYamlMetadata)
			o_Entry.f_KeyYaml().f_SetLeadingComment(fg_Move(_Comment));
	}

	template <typename tf_CObjectEntry, typename tf_CParseContext>
	void fg_SetYamlKeyLineComment(tf_CObjectEntry &o_Entry, NStr::CStr &&_Comment)
	{
		if constexpr (tf_CParseContext::mc_bRecordYamlMetadata)
			o_Entry.f_KeyYaml().f_SetLineComment(fg_Move(_Comment));
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_AttachYamlLeadingCommentToFirstChildOrValue(tf_CValue &o_Value, NStr::CStr &&_LeadingComment)
	{
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (_LeadingComment.f_IsEmpty())
				return;

			if (o_Value.f_IsArray() && o_Value.f_Array().f_GetLen() > 0)
			{
				auto &First = o_Value.f_Array()[0];
				_LeadingComment += First.f_Yaml().f_LeadingComment();
				fg_SetYamlValueLeadingComment<tf_CValue, tf_CParseContext>(First, fg_Move(_LeadingComment));

				return;
			}
			else if (o_Value.f_IsObject())
			{
				auto iFirst = o_Value.f_Object().f_OrderedIterator();
				if (iFirst)
				{
					auto KeyComment = iFirst->f_KeyYaml().f_LeadingComment();
					bool bShared = iFirst->f_Value().f_Yaml().f_LeadingComment() == KeyComment;

					_LeadingComment += KeyComment;
					if (bShared)
						fg_SetYamlValueLeadingComment<tf_CValue, tf_CParseContext>(iFirst->f_Value(), fg_TempCopy(_LeadingComment));
					fg_SetYamlKeyLeadingComment<decltype(*iFirst), tf_CParseContext>(*iFirst, fg_Move(_LeadingComment));

					return;
				}
			}

			_LeadingComment += o_Value.f_Yaml().f_LeadingComment();
			fg_SetYamlValueLeadingComment<tf_CValue, tf_CParseContext>(o_Value, fg_Move(_LeadingComment));
		}
	}

	template <typename tf_CValue>
	bool fg_IsYamlSequence(tf_CValue const &_Value)
	{
		if constexpr
		(
			requires
			{
				_Value.f_UserType();
			}
		)
		{
			if (_Value.f_EType() == EEJsonType_UserType)
				return _Value.f_UserType().m_Value.f_IsArray();
		}

		return _Value.f_IsArray();
	}

	// A comment that follows a nested sequence can become block scalar text when the emitter changes indentation.
	inline NStr::CStr fg_YamlCommentAtNodeIndent(NStr::CStr const &_Comment)
	{
		auto Lines = _Comment.f_Split("\n");
		for (auto &Line : Lines)
			Line = fg_TrimYamlCommentStart(Line);

		return NStr::CStr::fs_Join(Lines, "\n");
	}

	// Return true if the value is complete. Otherwise leave o_pParse at the content for the caller to resolve with the accumulated properties.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_never auto fg_ParseYamlBlockValueAfterLineBreak
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, TCYamlNodeProperties<tf_CValue, tf_CParseContext> &o_Properties
			, umint _Indent
			, smint _ContentParentIndent
			, EYamlBlockValue _ValueKind
		)
		-> bool
	{
		while (!*o_pParse || *o_pParse == '\r' || *o_pParse == '\n' || *o_pParse == '#')
		{
			auto pLineEnd = o_pParse;
			if (*o_pParse)
			{
				if (o_Properties.m_pEnd)
					o_pParse = o_Properties.m_pEnd;

				fg_ConsumeYamlLineEnd(o_pParse, _Context, o_Properties.m_LineComment);
			}

			o_Properties.m_pEnd = nullptr;

			decltype(o_Properties.m_LeadingComment) LeadingComment;
			auto pContentLine = o_pParse;
			fg_SkipYamlBlockBlankLines(pContentLine, _Context, LeadingComment);

			auto fKeepComment = [&]
				{
					if constexpr (!NTraits::cIsSame<decltype(LeadingComment), CEmpty>)
						o_Properties.m_LeadingComment += LeadingComment;
				}
			;

			umint nIndent = 0;
			while (pContentLine[nIndent] == ' ')
				++nIndent;

			auto pContent = pContentLine + nIndent;
			bool bHasProperties = !o_Properties.f_IsEmpty();
			bool bHasContent = *pContentLine && smint(nIndent) > _ContentParentIndent && !fg_AtYamlDocumentMarker(pContentLine, _Context.m_pStartParse);
			bool bTabbedContent = bHasContent && fg_SkipYamlTabsAfterIndent(pContent, _Context);

			if (bHasProperties && bHasContent)
			{
				if ((*pContent == '!' || *pContent == '&') && !fg_YamlLineHasKeyProperties(pContent))
				{
					o_pParse = pContent;
					o_Properties.f_Parse(o_pParse, _Context, _Anchors);
					fKeepComment();

					continue;
				}

				if (*pContent == '*' && !fg_YamlLineHasMappingIndicator(pContent))
					fg_ThrowYamlParseError(_Context, "YAML alias node must not specify properties", pContent);
			}

			// A tag or anchor after a tab can still apply to a block collection that starts on a later line.
			if (bTabbedContent && !bHasProperties)
			{
				o_pParse = pContent;
				fg_ParseYamlInlineOrNestedBlockValue(o_Value, o_pParse, _Context, _Anchors, _Indent, _ValueKind);
				fKeepComment();

				return true;
			}

			// The lookahead scans through comments, so it can mistake ']: ' in a comment for the end of a collection key.
			if (bHasProperties && bHasContent && (*pContent == '!' || *pContent == '&') && !fg_YamlLineHasMappingIndicator(pContent))
				fg_ThrowYamlParseError(_Context, "This looks like a flow collection used as a key. Only string keys are supported", fg_SkipYamlProperties(pContent));

			// Leave scalar text intact until the caller can apply its tag.
			if (bTabbedContent || (bHasProperties && bHasContent && !fg_YamlLineStartsBlockCollection(pContent)))
			{
				o_pParse = pContent;
				fKeepComment();

				return false;
			}

			bool bSameIndentSequence = _ValueKind != EYamlBlockValue::mc_Entry && nIndent == _Indent && *pContent == '-' && fg_IsYamlSeparation(pContent[1]);
			if (!bHasContent && !bSameIndentSequence)
			{
				bool bMappingKey = fg_IsYamlKeyNode(_Context, pContent);
				fg_SetYamlScalar(o_Value, NStr::CStr(), EYamlScalarStyle_Plain, o_Properties.m_TagResolved, _Context, pContent, bMappingKey);

				if (bMappingKey)
					o_Properties.f_CloseKeyAnchor(o_Value, EYamlScalarStyle_Plain, _Context, _Anchors);

				return true;
			}

			if constexpr (!tf_CParseContext::mc_bAllowBlockStyle)
				fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pLineEnd);

			fg_ParseYamlBlockNode(o_Value, o_pParse, _Context, _Anchors, _Indent, o_Properties.m_TagResolved.f_IsEmpty(), _ValueKind);

			if (!o_Properties.m_TagResolved.f_IsEmpty())
			{
				fg_ApplyYamlCollectionTag(o_Value, o_Properties.m_TagResolved);

				// Preserve the distinction between properties on a separate line and properties beside the entry indicator.
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Unspecified);
			}

			return true;
		}

		return false;
	}

	template <typename tf_CValue, typename tf_CParseContext>
	inline_always auto fg_ParseYamlBlockPlainScalar(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, NStr::CStr const &_TagResolved, smint _ParentIndent) -> void
	{
		if (fg_IsYamlIndicatorBeforePlainScalar(o_pParse, false))
			fg_ThrowYamlParseError(_Context, "This indicator cannot start a YAML plain scalar", o_pParse);

		auto fScanLine = [&](uch8 const *_pStart) inline_always_lambda
			{
				for (;; ++o_pParse)
				{
					while (!gc_YamlBlockPlainStops.m_rContains[*o_pParse])
						++o_pParse;

					if (!*o_pParse || *o_pParse == '\r' || *o_pParse == '\n')
						return;

					if (*o_pParse == '#' && (o_pParse == _pStart || o_pParse[-1] == ' ' || o_pParse[-1] == '\t'))
						return;

					if (*o_pParse == ':' && fg_IsYamlSeparation(o_pParse[1]))
						fg_ThrowYamlParseError(_Context, "Quote the YAML scalar to include a mapping separator", o_pParse);
				}
			}
		;

		auto pTokenStart = o_pParse;
		fScanLine(pTokenStart);

		umint nEmptyLines = 0;
		auto fNextLine = [&]() inline_always_lambda -> uch8 const *
			{
				if (*o_pParse != '\r' && *o_pParse != '\n')
					return nullptr;

				auto pNext = o_pParse;
				umint nIndent = 0;
				nEmptyLines = fg_SkipYamlLineBreakAndEmptyLines(pNext, nIndent);

				if (!*pNext || smint(nIndent) <= _ParentIndent || fg_AtYamlDocumentMarker(pNext, _Context.m_pStartParse))
					return nullptr;

				auto pContent = pNext + nIndent;
				while (*pContent == ' ' || *pContent == '\t')
					++pContent;

				return *pContent && *pContent != '#' ? pContent : nullptr;
			}
		;

		auto TokenRange = fg_MakeYamlTrimmedStringPtr(pTokenStart, o_pParse);
		auto pContent = fNextLine();
		if (!pContent)
		{
			fg_SetYamlScalar(o_Value, TokenRange, EYamlScalarStyle_Plain, _TagResolved, _Context, pTokenStart, fg_IsYamlKeyNode(_Context, o_pParse));

			return;
		}

		NStr::CStr Token = TokenRange;
		{
			NStr::CStr::CAppender Appender(Token);
			for (; pContent; pContent = fNextLine())
			{
				o_pParse = pContent;
				fScanLine(pContent);

				if (nEmptyLines == 0)
					Appender += ' ';

				for (umint iEmptyLine = 0; iEmptyLine < nEmptyLines; ++iEmptyLine)
					Appender += '\n';

				Appender += fg_MakeYamlTrimmedStringPtr(pContent, o_pParse);
			}
		}

		fg_SetYamlScalar(o_Value, fg_Move(Token), EYamlScalarStyle_Plain, _TagResolved, _Context, pTokenStart, fg_IsYamlKeyNode(_Context, o_pParse));
	}

	// Start after the entry indicator, or at the root. _Indent belongs to the enclosing collection even if the value starts on a later line.
	template <typename tf_CValue, typename tf_CParseContext>
	auto fg_ParseYamlInlineOrNestedBlockValue
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, umint _Indent
			, EYamlBlockValue _ValueKind
		)
		-> void
	{
		constexpr bool c_bRecordMetadata = tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		auto pSeparation = pParse;
		while (*pParse == ' ' || *pParse == '\t')
			++pParse;

		// A root scalar can continue in column zero.
		bool bRoot = _Context.m_ObjectArrayParseDepth == 0;
		smint ContentParentIndent = bRoot ? -1 : smint(_Indent);

		if (_ValueKind != EYamlBlockValue::mc_ImplicitValue && fg_YamlLineStartsBlockCollection(pParse))
		{
			for (; pSeparation != pParse; ++pSeparation)
			{
				if (*pSeparation == '\t')
					fg_ThrowYamlParseError(_Context, "Tabs are not allowed in YAML block indentation", pSeparation);
			}

			auto pLineStart = pParse;
			while (!fg_AtYamlLineStart(pLineStart, _Context.m_pStartParse))
				--pLineStart;

			if (*pParse == '-' && fg_IsYamlSeparation(pParse[1]))
				fg_ParseYamlBlockSequence(o_Value, pParse, _Context, _Anchors, umint(pParse - pLineStart), true);
			else
				fg_ParseYamlBlockMapping(o_Value, pParse, _Context, _Anchors, umint(pParse - pLineStart), true);

			return;
		}

		TCYamlNodeProperties<tf_CValue, tf_CParseContext> Properties;
		if (*pParse == '!' || *pParse == '&')
			Properties.f_Parse(pParse, _Context, _Anchors);

		if (!*pParse || *pParse == '\r' || *pParse == '\n' || *pParse == '#')
		{
			if (fg_ParseYamlBlockValueAfterLineBreak(o_Value, pParse, _Context, _Anchors, Properties, _Indent, ContentParentIndent, _ValueKind))
			{
				Properties.f_Apply(o_Value, _Context, _Anchors, !bRoot);

				return;
			}
		}

		_Context.m_ContentParentIndent = ContentParentIndent;

		TCConditional<c_bRecordMetadata, NStr::CStr, CEmpty> LineComment;
		if (*pParse == '|' || *pParse == '>')
		{
			if constexpr (!tf_CParseContext::mc_bAllowBlockStyle)
				fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pParse);

			auto pStart = pParse;
			bool bFolded = *pParse == '>';
			uch8 ChompIndicator = 0;
			smint BlockIndentHint = -1;
			auto Text = fg_ParseYamlBlockScalar(pParse, _Context, ContentParentIndent, bFolded, ChompIndicator, BlockIndentHint, LineComment);

			auto Style = bFolded ? EYamlScalarStyle_Folded : EYamlScalarStyle_Literal;
			bool bMappingKey = fg_IsYamlKeyNode(_Context, pParse);
			fg_SetYamlScalar(o_Value, fg_Move(Text), Style, Properties.m_TagResolved, _Context, pStart, bMappingKey);

			if (bMappingKey)
				Properties.f_CloseKeyAnchor(o_Value, Style, _Context, _Anchors);

			if constexpr (c_bRecordMetadata)
			{
				o_Value.f_Yaml().f_SetChompIndicator(ChompIndicator);
				o_Value.f_Yaml().f_SetBlockIndentHint(BlockIndentHint);
			}
		}
		else
		{
			auto pStart = pParse;
			if (*pParse == '*')
				fg_ParseYamlAliasNode(o_Value, pParse, _Context, _Anchors);
			else if (!fg_ParseYamlFlowOrQuotedContent(o_Value, pParse, _Context, _Anchors, Properties))
			{
				fg_ParseYamlBlockPlainScalar(o_Value, pParse, _Context, Properties.m_TagResolved, ContentParentIndent);

				if (fg_IsYamlKeyNode(_Context, pParse))
					Properties.f_CloseKeyAnchor(o_Value, EYamlScalarStyle_Plain, _Context, _Anchors);

				if constexpr (c_bRecordMetadata)
				{
					while (pParse > pStart && (pParse[-1] == ' ' || pParse[-1] == '\t'))
						--pParse;
				}
			}
			else if (*pStart == '[' || *pStart == '{')
			{
				auto pAfterCollection = pParse;
				while (*pAfterCollection == ' ' || *pAfterCollection == '\t')
					++pAfterCollection;

				if (*pAfterCollection == ':' && fg_IsYamlSeparation(pAfterCollection[1]))
					fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", pStart);
			}

			fg_ConsumeYamlLineEnd(pParse, _Context, LineComment);
		}

		if constexpr (c_bRecordMetadata)
		{
			if (!LineComment.f_IsEmpty())
				o_Value.f_Yaml().f_SetLineComment(fg_Move(LineComment));
		}

		Properties.f_Apply(o_Value, _Context, _Anchors, !bRoot);
	}

	// For a compact collection, o_pParse already points at the first entry on the same line as the enclosing indicator.
	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlBlockSequence(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, umint _Indent, bool _bCompact)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		o_Value.f_SetType(EJsonType_Array);
		fg_EnterYamlCollection(_Context, o_pParse);
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Block);

		tf_CValue *pLastChild = nullptr;
		if (_bCompact)
		{
			++pParse;
			pLastChild = &o_Value.f_Insert();
			fg_ParseYamlValueWithHooks
				(
					*pLastChild
					, pParse
					, _Context
					, [&] inline_always_lambda
					{
						fg_ParseYamlInlineOrNestedBlockValue(*pLastChild, pParse, _Context, _Anchors, _Indent);
					}
				)
			;
		}

		while (*pParse)
		{
			CMetadataString LeadingComment;
			CMetadataString TrailingCommentBeforeBlank;

			auto pLeading = fg_SkipYamlBlockEntryBlankLines(pParse, _Context, LeadingComment, _Indent, TrailingCommentBeforeBlank);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (pLastChild && !TrailingCommentBeforeBlank.f_IsEmpty())
					fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastChild, fg_Move(TrailingCommentBeforeBlank));
			}

			if (!*pParse)
			{
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (pLastChild && !LeadingComment.f_IsEmpty())
						fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastChild, fg_Move(LeadingComment));
				}

				break;
			}

			auto nIndent = fg_GetYamlLineIndent(pParse, _Context);
			if (nIndent != _Indent || fg_AtYamlDocumentMarker(pParse, _Context.m_pStartParse))
			{
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (pLastChild && !LeadingComment.f_IsEmpty())
						fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastChild, fg_Move(LeadingComment));
				}

				break;
			}

			auto pLine = pParse + nIndent;
			if (!(pLine[0] == '-' && (pLine[1] == ' ' || pLine[1] == '\t' || pLine[1] == '\r' || pLine[1] == '\n' || pLine[1] == 0)))
			{
				// Let the enclosing mapping attach comments to the field after a same-indent sequence.
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (_Context.m_ObjectArrayParseDepth > 1 && !LeadingComment.f_IsEmpty())
						pParse = pLeading;
				}

				break;
			}

			pParse = pLine + 1;
			auto &Child = o_Value.f_Insert();
			pLastChild = &Child;

			fg_ParseYamlValueWithHooks
				(
					Child
					, pParse
					, _Context
					, [&] inline_always_lambda
					{
						fg_ParseYamlInlineOrNestedBlockValue(Child, pParse, _Context, _Anchors, _Indent);
					}
				)
			;

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!LeadingComment.f_IsEmpty())
					fg_SetYamlValueLeadingComment<tf_CValue, tf_CParseContext>(Child, LeadingComment + Child.f_Yaml().f_LeadingComment());
			}
		}
	}

	// An explicit key can span lines or use a block scalar, so parse it as a node before checking its type.
	template <typename tf_CValue, typename tf_CParseContext, typename tf_CComment>
	inline_never auto fg_ParseYamlExplicitKey
		(
			CYamlMappingKey &o_Key
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, umint _Indent
			, tf_CComment &o_LeadingComment
			, tf_CComment &o_LineComment
		)
		-> void
	{
		auto pKeyStart = o_pParse;
		while (*pKeyStart == ' ' || *pKeyStart == '\t')
			++pKeyStart;

		if (*pKeyStart == '[' || *pKeyStart == '{' || (*pKeyStart == '-' && fg_IsYamlSeparation(pKeyStart[1])))
			fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", pKeyStart);

		tf_CValue Node;
		_Context.m_bInMappingKey = true;
		fg_ParseYamlInlineOrNestedBlockValue(Node, o_pParse, _Context, _Anchors, _Indent, EYamlBlockValue::mc_ExplicitValue);
		_Context.m_bInMappingKey = false;

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			o_LineComment = Node.f_Yaml().f_LineComment();
			o_LeadingComment += Node.f_Yaml().f_LeadingComment();
		}

		fg_SetYamlKeyFromNode(o_Key, fg_Move(Node), _Context, pKeyStart);
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_ParseYamlBlockMapping(tf_CValue &o_Value, uch8 const * &o_pParse, tf_CParseContext &_Context, TCYamlAnchors<tf_CValue> &_Anchors, umint _Indent, bool _bCompact)
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		o_Value.f_SetType(EJsonType_Object);

		fg_EnterYamlCollection(_Context, o_pParse);
		auto DepthCleanup = g_OnScopeExit / [&]
			{
				--_Context.m_ObjectArrayParseDepth;
			}
		;

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Block);

		tf_CValue *pLastValue = nullptr;
		bool bAtCompactEntry = _bCompact;
		while (*pParse)
		{
			CMetadataString LeadingComment;
			CMetadataString TrailingCommentBeforeBlank;

			if (!bAtCompactEntry)
				fg_SkipYamlBlockEntryBlankLines(pParse, _Context, LeadingComment, _Indent, TrailingCommentBeforeBlank);

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!LeadingComment.f_IsEmpty() && pLastValue && fg_IsYamlSequence(*pLastValue))
					LeadingComment = fg_YamlCommentAtNodeIndent(LeadingComment);
				if (pLastValue && !TrailingCommentBeforeBlank.f_IsEmpty())
					fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastValue, fg_Move(TrailingCommentBeforeBlank));
			}

			if (!*pParse)
			{
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (pLastValue && !LeadingComment.f_IsEmpty())
						fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastValue, fg_Move(LeadingComment));
				}

				break;
			}

			auto pLine = pParse;
			if (!bAtCompactEntry)
			{
				auto nIndent = fg_GetYamlLineIndent(pParse, _Context);
				if (nIndent != _Indent || fg_AtYamlDocumentMarker(pParse, _Context.m_pStartParse))
				{
					if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					{
						if (pLastValue && !LeadingComment.f_IsEmpty())
						{
							if (_bCompact)
								LeadingComment = fg_YamlCommentAtNodeIndent(LeadingComment);

							fg_SetYamlValueTrailingComment<tf_CValue, tf_CParseContext>(*pLastValue, fg_Move(LeadingComment));
						}
					}

					break;
				}

				pLine += nIndent;
			}

			bool bExplicitKey = *pLine == '?' && fg_IsYamlSeparation(pLine[1]);

			auto pKeyStart = pLine;
			CYamlMappingKey Key;
			CMetadataString ExplicitKeyLineComment;

			if (bExplicitKey)
			{
				++pLine;
				fg_ParseYamlExplicitKey(Key, pLine, _Context, _Anchors, _Indent, LeadingComment, ExplicitKeyLineComment);
			}
			else
			{
				uch8 const *pWhitespaceStart = nullptr;
				fg_ParseYamlProperties(pLine, _Context, Key.m_AnchorName, Key.m_TagHandle, Key.m_TagSuffix, Key.m_TagResolved, pWhitespaceStart);

				if (*pLine == '\'')
				{
					Key.m_ScalarStyle = EYamlScalarStyle_SingleQuoted;
					fg_ParseYamlSingleQuotedScalar<EYamlQuotedLines::mc_One>(Key.m_Key, pLine, _Context);
				}
				else if (*pLine == '"')
				{
					Key.m_ScalarStyle = EYamlScalarStyle_DoubleQuoted;
					fg_ParseYamlDoubleQuotedScalar<EYamlQuotedLines::mc_One>(Key.m_Key, pLine, _Context);
				}
				else if (*pLine == '*')
					fg_ParseYamlAliasKey(Key, pLine, _Context, _Anchors, pKeyStart);
				else
				{
					if (*pLine == '[' || *pLine == '{')
						fg_ThrowYamlParseError(_Context, "complex YAML keys not supported", pLine);

					auto pKeyTextStart = pLine;
					while (true)
					{
						while (!gc_YamlBlockPlainStops.m_rContains[*pLine])
							++pLine;

						if (!*pLine || *pLine == '\r' || *pLine == '\n')
							break;

						if (*pLine == ':' && fg_IsYamlSeparation(pLine[1]))
							break;

						if (*pLine == '#' && (pLine == pKeyTextStart || pLine[-1] == ' ' || pLine[-1] == '\t'))
							break;

						++pLine;
					}

					if (*pLine == ':' && pLine != pKeyTextStart && fg_IsYamlIndicatorBeforePlainScalar(pKeyTextStart, false))
						fg_ThrowYamlParseError(_Context, "This indicator cannot start a YAML plain scalar", pKeyTextStart);

					Key.m_Key = fg_MakeYamlTrimmedString(pKeyTextStart, pLine);
				}

				while (*pLine == ' ' || *pLine == '\t')
					++pLine;
			}

			bool bHasValue = true;
			auto pAfterKey = pLine;
			if (bExplicitKey)
			{
				CMetadataString ValueLeadingComment;
				fg_SkipYamlBlockBlankLines(pLine, _Context, ValueLeadingComment);

				bHasValue = fg_GetYamlLineIndent(pLine, _Context) == _Indent && pLine[_Indent] == ':' && fg_IsYamlSeparation(pLine[_Indent + 1]);
				if (bHasValue)
				{
					pLine += _Indent;

					if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
						LeadingComment += ValueLeadingComment;
				}
			}
			else if (*pLine != ':' || !fg_IsYamlSeparation(pLine[1]))
			{
				if (bAtCompactEntry)
					fg_ThrowYamlParseError(_Context, "Expected ':' after YAML mapping key", pLine);

				break;
			}
			else
			{
				fg_CheckYamlImplicitKeyLength(_Context, pKeyStart, pLine);
				fg_ResolveYamlKey(Key, _Context, _Anchors, pKeyStart);
			}

			bAtCompactEntry = false;

			pParse = bHasValue ? pLine + 1 : pAfterKey;
			auto &Entry = fg_CreateYamlMember(o_Value, fg_Move(Key), _Context, pKeyStart);
			pLastValue = &Entry.f_Value();

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (!ExplicitKeyLineComment.f_IsEmpty())
					Entry.f_KeyYaml().f_SetLineComment(fg_Move(ExplicitKeyLineComment));

				if (!LeadingComment.f_IsEmpty())
					fg_SetYamlKeyLeadingComment<decltype(Entry), tf_CParseContext>(Entry, fg_TempCopy(LeadingComment));
			}

			auto fShareLeadingComment = [&]
				{
					if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					{
						if (!Entry.f_Value().f_Yaml().f_LeadingComment().f_IsEmpty())
							fg_SeparateYamlValueComment(Entry);
						else if (!LeadingComment.f_IsEmpty())
							fg_SetYamlValueLeadingComment<tf_CValue, tf_CParseContext>(Entry.f_Value(), fg_Move(LeadingComment));
					}
				}
			;

			if (!bHasValue)
			{
				fg_SetYamlMissingValue(Entry.f_Value(), pParse, _Context);
				fShareLeadingComment();
				continue;
			}

			auto ValueKind = bExplicitKey ? EYamlBlockValue::mc_ExplicitValue : EYamlBlockValue::mc_ImplicitValue;
			auto fParseInline = [&] inline_always_lambda
				{
					fg_ParseYamlValueWithHooks
						(
							Entry.f_Value()
							, pParse
							, _Context
							, [&] inline_always_lambda
							{
								fg_ParseYamlInlineOrNestedBlockValue(Entry.f_Value(), pParse, _Context, _Anchors, _Indent, ValueKind);
							}
						)
					;
				}
			;

			auto pCommentStart = pParse;
			while (*pParse == ' ' || *pParse == '\t')
				++pParse;

			if (*pParse == '#')
			{
				pParse = pCommentStart;

				CMetadataString KeyLineComment;
				fg_ConsumeYamlLineEnd(pParse, _Context, KeyLineComment);

				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
				{
					if (!KeyLineComment.f_IsEmpty())
						fg_SetYamlKeyLineComment<decltype(Entry), tf_CParseContext>(Entry, Entry.f_KeyYaml().f_LineComment() + KeyLineComment);
				}

				CMetadataString LeadingComment;
				auto pValue = pParse;
				fg_SkipYamlBlockBlankLines(pValue, _Context, LeadingComment);

				umint nValueIndent = 0;
				while (pValue[nValueIndent] == ' ')
					++nValueIndent;

				// A mapping value may be a block sequence at the same indentation as its key.
				bool bSameIndentSequence = *pValue && nValueIndent == _Indent && pValue[nValueIndent] == '-' && fg_IsYamlSeparation(pValue[nValueIndent + 1]);

				if (!*pValue || (nValueIndent <= _Indent && !bSameIndentSequence))
				{
					fg_SetYamlMissingValue(Entry.f_Value(), pParse, _Context);

					// The two extra spaces are required for leading comments here. Less-indented comments can still trail the missing value.
					LeadingComment = {};
					fg_SkipYamlBlockBlankLines(pParse, _Context, LeadingComment, _Indent + 2);
				}
				else if (auto pContent = pValue + nValueIndent; fg_SkipYamlTabsAfterIndent(pContent, _Context))
				{
					pParse = pContent;
					fParseInline();
				}
				else
				{
					pParse = pValue;
					fg_ParseYamlValueWithHooks
						(
							Entry.f_Value()
							, pParse
							, _Context
							, [&] inline_always_lambda
							{
								fg_ParseYamlBlockNode(Entry.f_Value(), pParse, _Context, _Anchors, _Indent, true, ValueKind);
							}
						)
					;
				}

				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					fg_AttachYamlLeadingCommentToFirstChildOrValue<tf_CValue, tf_CParseContext>(Entry.f_Value(), fg_Move(LeadingComment));
			}
			else
				fParseInline();

			fShareLeadingComment();
		}
	}

	template <typename tf_CValue, typename tf_CParseContext>
	auto fg_ParseYamlBlockNode
		(
			tf_CValue &o_Value
			, uch8 const * &o_pParse
			, tf_CParseContext &_Context
			, TCYamlAnchors<tf_CValue> &_Anchors
			, umint _ParentIndent
			, bool _bStandaloneNode
			, EYamlBlockValue _ValueKind
		)
		-> void
	{
		using CMetadataString = TCConditional<tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		if constexpr (!tf_CParseContext::mc_bAllowBlockStyle)
			fg_ThrowYamlParseError(_Context, "Block-style YAML is not allowed in this context", pParse);

		CMetadataString LeadingComment;
		fg_SkipYamlBlockBlankLines(pParse, _Context, LeadingComment);

		auto nIndent = fg_GetYamlLineIndent(pParse, _Context);
		auto pLine = pParse + nIndent;
		if (pLine[0] == '-' && (pLine[1] == ' ' || pLine[1] == '\t' || pLine[1] == '\r' || pLine[1] == '\n' || pLine[1] == 0))
			fg_ParseYamlBlockSequence(o_Value, pParse, _Context, _Anchors, nIndent);
		else if (pLine[0] == '{' || pLine[0] == '[')
		{
			pParse = pLine;
			fg_ParseYamlInlineOrNestedBlockValue(o_Value, pParse, _Context, _Anchors, _ParentIndent);
		}
		else if ((pLine[0] == '?' && fg_IsYamlSeparation(pLine[1])) || fg_YamlLineHasMappingIndicator(pLine))
			fg_ParseYamlBlockMapping(o_Value, pParse, _Context, _Anchors, nIndent);
		else
		{
			pParse = pLine;

			fg_ParseYamlInlineOrNestedBlockValue(o_Value, pParse, _Context, _Anchors, _ParentIndent, _ValueKind);

			if constexpr
			(
				tf_CValue::mc_bPreserveYamlMetadata
				&& tf_CParseContext::mc_bRecordYamlMetadata
				&& requires
				{
					o_Value.f_EType();
					o_Value.f_UserType();
				}
			)
			{
				if (_bStandaloneNode && o_Value.f_EType() == EEJsonType_UserType)
					o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Block);
			}

			if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			{
				if (_bStandaloneNode && (o_Value.f_IsObject() || o_Value.f_IsArray()) && o_Value.f_Yaml().f_HasTag())
					o_Value.f_Yaml().f_SetNodeStyle(EYamlNodeStyle_Block);
			}
		}

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
			fg_AttachYamlLeadingCommentToFirstChildOrValue<tf_CValue, tf_CParseContext>(o_Value, fg_Move(LeadingComment));
	}
}
