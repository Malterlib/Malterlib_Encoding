// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	enum EYamlColorToken
	{
		EYamlColorToken_Key
		, EYamlColorToken_String
		, EYamlColorToken_Number
		, EYamlColorToken_Constant
		, EYamlColorToken_Comment
		, EYamlColorToken_Metadata // Tags, anchors, aliases, and document directives
	};

	template <typename t_CStr>
	concept cYamlColorSink = requires (t_CStr &_String)
		{
			_String.f_YamlColorBegin(EYamlColorToken_Key);
			_String.f_YamlColorEnd();
		}
	;

	// The non-trivial destructor keeps -Wunused-variable quiet for plain string sinks.
	struct CYamlColorScopeNone
	{
		~CYamlColorScopeNone()
		{
		}
	};

	template <typename tf_CStr>
	inline_always auto fg_YamlColorScope(tf_CStr &o_String, EYamlColorToken _Token)
	{
		if constexpr (cYamlColorSink<tf_CStr>)
		{
			o_String.f_YamlColorBegin(_Token);
			return g_OnScopeExit / [&o_String]
				{
					o_String.f_YamlColorEnd();
				}
			;
		}
		else
			return CYamlColorScopeNone{};
	}

	inline bool fg_YamlParseNDigits(ch8 const * &o_pParse, aint _nDigits, int64 &o_Value)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		o_Value = 0;
		for (aint iDigit = 0; iDigit < _nDigits; ++iDigit)
		{
			if (pParse[iDigit] < '0' || pParse[iDigit] > '9')
				return false;
			o_Value = o_Value * 10 + (pParse[iDigit] - '0');
		}
		pParse += _nDigits;

		return true;
	}

	inline bool fg_YamlParseVariableDigits(ch8 const * &o_pParse, aint _nMinDigits, aint _nMaxDigits, int64 &o_Value)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		o_Value = 0;
		aint nDigits = 0;
		while (nDigits < _nMaxDigits && *pParse >= '0' && *pParse <= '9')
		{
			o_Value = o_Value * 10 + (*pParse - '0');
			++pParse;
			++nDigits;
		}

		return nDigits >= _nMinDigits;
	}

	template <typename tf_CParseContext>
	void fg_ThrowYamlParseError(tf_CParseContext const &_Context, NStr::CStr const &_Error, uch8 const *_pLocation)
	{
		NJson::fg_ThrowJsonParseError<tf_CParseContext>(_Context, _Error, _pLocation);
	}

	template <typename tf_CParseContext>
	inline_always void fg_AssertExclusiveRecording()
	{
		static_assert
			(
				!tf_CParseContext::mc_bRecordComments
				, "YAML parse contexts must not set mc_bRecordComments; YAML records comments into CYamlValueMetadataSlots via mc_bRecordYamlMetadata"
			)
		;
	}

	consteval CYamlCharacterSet fg_MakeYamlCharacterSet(ch8 const *_pCharacters, umint _nCharacters)
	{
		CYamlCharacterSet Set;
		for (umint iCharacter = 0; iCharacter < _nCharacters; ++iCharacter)
			Set.m_rContains[uch8(_pCharacters[iCharacter])] = true;

		return Set;
	}

	// Each scan must stop at the null terminator, even when no indicator follows the text.
	inline constexpr CYamlCharacterSet gc_YamlFlowPlainStops = fg_MakeYamlCharacterSet("\0\r\n#:,[]{}", 10);
	inline constexpr CYamlCharacterSet gc_YamlBlockPlainStops = fg_MakeYamlCharacterSet("\0\r\n#:", 5);
	inline constexpr CYamlCharacterSet gc_YamlFlowIndicators = fg_MakeYamlCharacterSet(",[]{}", 5);

	inline bool fg_IsYamlSeparation(uch8 _Char)
	{
		return _Char == 0 || _Char == ' ' || _Char == '\t' || _Char == '\r' || _Char == '\n';
	}

	inline bool fg_IsYamlDocumentMarker(uch8 const *_pParse, uch8 _MarkerChar)
	{
		return _pParse[0] == _MarkerChar && _pParse[1] == _MarkerChar && _pParse[2] == _MarkerChar && fg_IsYamlSeparation(_pParse[3]);
	}

	// Advance from a line break to the start of the next nonempty line or the final unterminated line.
	// Return the number of intervening blank lines. o_nIndent counts only leading spaces.
	inline_always umint fg_SkipYamlLineBreakAndEmptyLines(uch8 const * &o_pParse, umint &o_nIndent)
	{
		umint nEmptyLines = 0;
		while (true)
		{
			if (*o_pParse == '\r' && o_pParse[1] == '\n')
				o_pParse += 2;
			else
				++o_pParse;

			auto pLine = o_pParse;
			while (*pLine == ' ')
				++pLine;

			o_nIndent = umint(pLine - o_pParse);

			while (*pLine == ' ' || *pLine == '\t')
				++pLine;

			if (*pLine != '\r' && *pLine != '\n')
				return nEmptyLines;

			++nEmptyLines;
			o_pParse = pLine;
		}
	}

	inline bool fg_IsYamlCommentStart(uch8 const *_pParse, uch8 const *_pStart)
	{
		return *_pParse == '#' && (_pParse == _pStart || fg_IsYamlSeparation(_pParse[-1]));
	}

	inline bool fg_AtYamlLineStart(uch8 const *_pParse, uch8 const *_pStart)
	{
		return _pParse == _pStart || _pParse[-1] == '\n' || _pParse[-1] == '\r';
	}

	// Advance from a line break to the next nonblank character or end of input. Return the number of intervening blank lines for folding.
	// Blank lines and, in token mode, comment lines are exempt from indentation checks. Inside quotes, a leading '#' is content.
	template <EYamlFlowText tf_Text, typename tf_CParseContext>
	inline_always umint fg_SkipYamlFlowLineBreak(uch8 const * &o_pParse, tf_CParseContext const &_Context)
	{
		umint nIndent = 0;
		umint nEmptyLines = fg_SkipYamlLineBreakAndEmptyLines(o_pParse, nIndent);

		auto pLine = o_pParse;
		o_pParse += nIndent;
		while (*o_pParse == ' ' || *o_pParse == '\t')
			++o_pParse;

		if (!*o_pParse || (tf_Text == EYamlFlowText::mc_Tokens && *o_pParse == '#'))
			return nEmptyLines;

		if (nIndent == 0 && (fg_IsYamlDocumentMarker(pLine, '-') || fg_IsYamlDocumentMarker(pLine, '.')))
			fg_ThrowYamlParseError(_Context, "YAML document marker inside a flow collection or a quoted scalar", pLine);

		// A closing bracket may align with the enclosing block. Inside quotes the same character is ordinary text.
		if (smint(nIndent) <= _Context.m_ContentParentIndent)
		{
			bool bClosingBracket = tf_Text == EYamlFlowText::mc_Tokens && (*o_pParse == ']' || *o_pParse == '}');
			if (smint(nIndent) < _Context.m_ContentParentIndent || !bClosingBracket)
				fg_ThrowYamlParseError(_Context, "Insufficient indentation on YAML continuation line", o_pParse);
		}

		return nEmptyLines;
	}

	constexpr inline_always bool fg_IsYamlUnprintableStart(uch8 _Character)
	{
		return (_Character < 0x20) | (_Character >= 0x7f);
	}

	consteval CYamlCharacterSet fg_MakeYamlUnprintableSet(ch8 const *_pCharacters, umint _nCharacters)
	{
		CYamlCharacterSet Set = fg_MakeYamlCharacterSet(_pCharacters, _nCharacters);
		for (umint iCharacter = 0; iCharacter < 256; ++iCharacter)
			Set.m_rContains[iCharacter] = Set.m_rContains[iCharacter] || fg_IsYamlUnprintableStart(uch8(iCharacter));

		return Set;
	}

	inline constexpr CYamlCharacterSet gc_YamlUnprintableStarts = fg_MakeYamlUnprintableSet("", 0);
	inline constexpr CYamlCharacterSet gc_YamlPlainTextStops = fg_MakeYamlUnprintableSet(",[]{}: ", 7);
	inline constexpr CYamlCharacterSet gc_YamlDoubleQuotedStops = fg_MakeYamlUnprintableSet("\"\\", 2);

	constexpr smint gc_YamlInvalidText = 0x110000;

	// Return -1 for printable text, the code point for controls other than U+0085 or for U+FEFF, U+FFFE and U+FFFF, and gc_YamlInvalidText for invalid UTF-8.
	// o_nBytes is the character width in bytes, or one for invalid input. Callers handle permitted white space separately.
	inline smint fg_GetYamlUnprintable(ch8 const *_pText, umint &o_nBytes)
	{
		auto pText = reinterpret_cast<uch8 const *>(_pText);
		auto First = pText[0];

		o_nBytes = 1;
		if (First < 0x80)
			return First < 0x20 || First == 0x7f ? First : -1;

		auto fIsContinuation = [&](umint _iByte) inline_always_lambda
			{
				return (pText[_iByte] & 0xc0) == 0x80;
			}
		;

		if (First < 0xc2 || First > 0xf4 || !fIsContinuation(1))
			return gc_YamlInvalidText;

		if (First < 0xe0)
		{
			o_nBytes = 2;

			return First == 0xc2 && pText[1] < 0xa0 && pText[1] != 0x85 ? pText[1] : -1;
		}

		if (!fIsContinuation(2))
			return gc_YamlInvalidText;

		if (First < 0xf0)
		{
			// Reject overlong encodings and UTF-16 surrogates.
			if ((First == 0xe0 && pText[1] < 0xa0) || (First == 0xed && pText[1] >= 0xa0))
				return gc_YamlInvalidText;

			o_nBytes = 3;
			if (First == 0xef && pText[1] == 0xbb && pText[2] == 0xbf)
				return 0xfeff;

			return First == 0xef && pText[1] == 0xbf && pText[2] >= 0xbe ? 0xffc0 + (pText[2] & 0x3f) : -1;
		}

		if (!fIsContinuation(3) || (First == 0xf0 && pText[1] < 0x90) || (First == 0xf4 && pText[1] >= 0x90))
			return gc_YamlInvalidText;

		o_nBytes = 4;

		return -1;
	}

	constexpr umint gc_YamlScanBlockSize = 64;

	// The preceding three bytes must be readable and already checked. They determine which bytes must be UTF-8 continuations.
	// Keep the checks independent so the compiler can vectorize them. A false result requires a character-by-character check.
	inline_always bool fg_IsYamlPrintableBlock(uch8 const *_pBlock)
	{
		uch8 bControl = 0;
		uch8 AllBits = _pBlock[-1] | _pBlock[-2] | _pBlock[-3];
		for (umint iByte = 0; iByte < gc_YamlScanBlockSize; ++iByte)
		{
			uch8 Byte = _pBlock[iByte];
			AllBits |= Byte;
			bControl |= uch8(((Byte < 0x20) & (Byte != '\t') & (Byte != '\r') & (Byte != '\n')) | (Byte == 0x7f));
		}

		if (bControl || AllBits < 0x80)
			return !bControl;

		uch8 bBad = 0;
		for (umint iByte = 0; iByte < gc_YamlScanBlockSize; ++iByte)
		{
			uch8 Byte = _pBlock[iByte];
			uch8 Previous = _pBlock[smint(iByte) - 1];
			uch8 bInCharacter = (Previous >= 0xc0) | (_pBlock[smint(iByte) - 2] >= 0xe0) | (_pBlock[smint(iByte) - 3] >= 0xf0);
			uch8 bContinuation = (Byte & 0xc0) == 0x80;

			bBad |= bInCharacter ^ bContinuation;
			bBad |= (Byte == 0xc0) | (Byte == 0xc1) | (Byte >= 0xf5);
			bBad |= ((Previous == 0xc2) | (Previous == 0xe0)) & (Byte < 0xa0); // C1 controls (including U+0085 for individual checking) and overlong encodings
			bBad |= ((Previous == 0xed) & (Byte >= 0xa0)) | ((Previous == 0xf0) & (Byte < 0x90)) | ((Previous == 0xf4) & (Byte >= 0x90)); // Surrogates or invalid four-byte sequences
			bBad |= (Previous == 0xef) & ((Byte == 0xbb) | (Byte == 0xbf)); // Possible U+FEFF, U+FFFE or U+FFFF
		}

		return !bBad;
	}

	// Return the first byte requiring a context check in [_pStart, _pEnd), or _pEnd if all bytes are printable or white space.
	inline_never inline uch8 const *fg_FindYamlUnprintable(uch8 const *_pStart, uch8 const *_pEnd)
	{
		auto pParse = _pStart;
		while (pParse < _pEnd)
		{
			if (pParse - _pStart >= 3)
			{
				while (umint(_pEnd - pParse) >= gc_YamlScanBlockSize && fg_IsYamlPrintableBlock(pParse))
					pParse += gc_YamlScanBlockSize;

				// A block boundary can split a UTF-8 sequence. Resume at its leading byte.
				for (smint iByte = -1; iByte >= -3 && pParse[iByte] >= 0x80; --iByte)
				{
					if (pParse[iByte] >= 0xc0)
					{
						pParse += iByte;
						break;
					}
				}
			}

			auto pBlockEnd = pParse + fg_Min(gc_YamlScanBlockSize, umint(_pEnd - pParse));
			while (pParse < pBlockEnd)
			{
				umint nBytes = 1;
				bool bWhiteSpace = *pParse == '\t' || *pParse == '\r' || *pParse == '\n';
				if (gc_YamlUnprintableStarts.m_rContains[*pParse] && !bWhiteSpace && fg_GetYamlUnprintable(reinterpret_cast<ch8 const *>(pParse), nBytes) >= 0)
					return pParse;

				pParse += nBytes;
			}
		}

		return _pEnd;
	}

	// Defer the decision until the parser knows whether the character is quoted. Raw C0 controls other than tab, CR and LF always fail.
	template <typename tf_CParseContext>
	inline_never void fg_FindNextYamlUnprintable(tf_CParseContext &_Context, uch8 const *_pStart)
	{
		auto pFound = fg_FindYamlUnprintable(_pStart, _Context.m_pEnd);
		if (pFound != _Context.m_pEnd && *pFound < 0x20)
			fg_ThrowYamlParseError(_Context, "Unescaped control character in YAML", pFound);

		_Context.m_pUnprintable = pFound == _Context.m_pEnd ? nullptr : pFound;
	}

	inline bool fg_IsYamlByteOrderMark(uch8 const *_pText)
	{
		return _pText[0] == 0xef && _pText[1] == 0xbb && _pText[2] == 0xbf;
	}

	// Even inside quotes, check the remaining bytes for raw C0 controls before resuming the document scan at _pEnd.
	template <typename tf_CParseContext>
	inline_never void fg_PassYamlUnprintable(tf_CParseContext &_Context, uch8 const *_pEnd)
	{
		for (auto pParse = _Context.m_pUnprintable; pParse != _pEnd; ++pParse)
		{
			if (*pParse < 0x20 && *pParse != '\t' && *pParse != '\r' && *pParse != '\n')
				fg_ThrowYamlParseError(_Context, "Unescaped control character in YAML", pParse);
		}

		fg_FindNextYamlUnprintable(_Context, _pEnd);
	}

	// Quoted scalars preserve invalid UTF-8 as JSON strings do. A pending byte before this scalar still needs to be reported.
	template <typename tf_CParseContext>
	inline_always void fg_PassYamlQuotedScalar(tf_CParseContext &_Context, uch8 const *_pStart, uch8 const *_pEnd)
	{
		if (_Context.m_pUnprintable && _Context.m_pUnprintable >= _pStart && _Context.m_pUnprintable < _pEnd)
			fg_PassYamlUnprintable(_Context, _pEnd);
	}

	constexpr umint gc_YamlImplicitKeyMaxLen = 1024;

	// Count from the first property or the key itself up to the colon, including any intervening white space. The byte count is an upper bound.
	template <typename tf_CParseContext>
	inline_always void fg_CheckYamlImplicitKeyLength(tf_CParseContext &_Context, uch8 const *_pStart, uch8 const *_pEnd)
	{
		if (umint(_pEnd - _pStart) <= gc_YamlImplicitKeyMaxLen)
			return;

		umint nCharacters = 0;
		for (auto pParse = _pStart; pParse != _pEnd; ++pParse)
			nCharacters += (*pParse & 0xc0) != 0x80;

		if (nCharacters > gc_YamlImplicitKeyMaxLen)
			fg_ThrowYamlParseError(_Context, "Use '?' when the YAML key, its properties and whitespace before ':' exceed 1024 characters", _pStart);
	}

	// Include the depth of an expanded alias without entering its collections again.
	template <typename tf_CParseContext>
	inline_always void fg_CheckYamlDepth(tf_CParseContext &_Context, umint _nDepth, uch8 const *_pStart)
	{
		umint nDepth = _Context.m_ObjectArrayParseDepth + _nDepth;
		if (nDepth > tf_CParseContext::mc_nMaxDepth)
			fg_ThrowYamlParseError(_Context, "YAML collection nesting limit exceeded", _pStart);

		_Context.m_nDeepest = fg_Max(_Context.m_nDeepest, nDepth);
	}

	// The caller must decrement m_ObjectArrayParseDepth on leaving the collection.
	template <typename tf_CParseContext>
	inline_always void fg_EnterYamlCollection(tf_CParseContext &_Context, uch8 const *_pStart)
	{
		fg_CheckYamlDepth(_Context, 1, _pStart);
		++_Context.m_ObjectArrayParseDepth;
	}

	inline bool fg_IsYamlTrimChar(uch8 _Char)
	{
		return _Char == ' ' || _Char == '\t' || _Char == '\n' || _Char == '\r';
	}

	inline_always void fg_TrimYamlStringRange(uch8 const * &o_pStart, uch8 const * &o_pEnd)
	{
		while (o_pStart < o_pEnd && fg_IsYamlTrimChar(*o_pStart))
			++o_pStart;

		while (o_pEnd > o_pStart && fg_IsYamlTrimChar(o_pEnd[-1]))
			--o_pEnd;
	}

	// Use the stored length because a comment supplied by the caller can contain embedded nulls.
	inline NStr::CStr fg_TrimYamlCommentStart(NStr::CStr const &_Comment)
	{
		auto pStart = _Comment.f_GetStr();
		auto pEnd = pStart + _Comment.f_GetLen();
		while (pStart != pEnd && fg_IsYamlTrimChar(uch8(*pStart)))
			++pStart;

		return NStr::CStr(pStart, pEnd - pStart);
	}

	inline NStr::CStr fg_MakeYamlTrimmedString(uch8 const *_pStart, uch8 const *_pEnd)
	{
		fg_TrimYamlStringRange(_pStart, _pEnd);

		return NStr::CStr(reinterpret_cast<ch8 const *>(_pStart), _pEnd - _pStart);
	}

	inline_always NStr::CStrPtr fg_MakeYamlTrimmedStringPtr(uch8 const *_pStart, uch8 const *_pEnd)
	{
		fg_TrimYamlStringRange(_pStart, _pEnd);

		NStr::CStrPtr Return;
		Return.f_SetConstPtr(reinterpret_cast<ch8 const *>(_pStart), _pEnd - _pStart);

		return Return;
	}

	// A plain scalar scan can leave o_pParse at '#'. In that case the recorded comment includes at most one preceding space or tab.
	// In flow mode, line breaks also trigger indentation checks.
	template <bool tf_bFlow, typename tf_CParseContext, typename tf_CComments>
	inline_always void fg_SkipYamlSeparation(uch8 const * &o_pParse, tf_CParseContext const &_Context, tf_CComments &o_Comments)
	{
		constexpr bool c_bRecordComments = !NTraits::cIsSame<tf_CComments, CEmpty>;

		auto pComment = o_pParse;
		if (c_bRecordComments && *o_pParse == '#' && o_pParse != _Context.m_pStartParse && (o_pParse[-1] == ' ' || o_pParse[-1] == '\t'))
			--pComment;

		while (true)
		{
			while (*o_pParse == ' ' || *o_pParse == '\t')
				++o_pParse;

			while (*o_pParse == '\r' || *o_pParse == '\n')
			{
				if constexpr (tf_bFlow)
					fg_SkipYamlFlowLineBreak<EYamlFlowText::mc_Tokens>(o_pParse, _Context);
				else
				{
					umint nIndent = 0;
					fg_SkipYamlLineBreakAndEmptyLines(o_pParse, nIndent);
					while (*o_pParse == ' ' || *o_pParse == '\t')
						++o_pParse;
				}

				if constexpr (c_bRecordComments)
				{
					pComment = o_pParse;
					while (!fg_AtYamlLineStart(pComment, _Context.m_pStartParse))
						--pComment;
				}
			}

			if (!fg_IsYamlCommentStart(o_pParse, _Context.m_pStartParse))
				return;

			while (*o_pParse && *o_pParse != '\r' && *o_pParse != '\n')
				++o_pParse;

			if constexpr (c_bRecordComments)
			{
				NStr::CStr::CAppender Appender(o_Comments);
				Appender.f_AddString(reinterpret_cast<ch8 const *>(pComment), o_pParse - pComment);
				Appender += '\n';
			}
		}
	}

	// Report the first pending byte only once parsing has reached it.
	template <typename tf_CParseContext>
	void fg_CheckYamlUnprintable(tf_CParseContext const &_Context, uch8 const *_pEnd)
	{
		if (!_Context.m_pUnprintable || _Context.m_pUnprintable >= _pEnd)
			return;

		umint nBytes = 0;
		if (fg_GetYamlUnprintable(reinterpret_cast<ch8 const *>(_Context.m_pUnprintable), nBytes) == gc_YamlInvalidText)
			fg_ThrowYamlParseError(_Context, "Invalid UTF-8 outside a quoted YAML scalar", _Context.m_pUnprintable);

		fg_ThrowYamlParseError(_Context, "This character requires a quoted YAML scalar", _Context.m_pUnprintable);
	}

	template <bool tf_bFlow, typename tf_CParseContext>
	inline_always void fg_SkipYamlSeparation(uch8 const * &o_pParse, tf_CParseContext const &_Context)
	{
		CEmpty Comments;
		fg_SkipYamlSeparation<tf_bFlow>(o_pParse, _Context, Comments);
	}

	template <typename tf_CParseContext>
	void fg_EnsureYamlTagHandles(tf_CParseContext &_Context);

	inline NStr::CStr fg_ParseYamlDirectiveToken(uch8 const * &o_pParse)
	{
		auto pStart = o_pParse;
		while (*o_pParse && *o_pParse != ' ' && *o_pParse != '\t' && *o_pParse != '\r' && *o_pParse != '\n')
			++o_pParse;

		return NStr::CStr(reinterpret_cast<ch8 const *>(pStart), o_pParse - pStart);
	}

	// YAML ns-word-char restricts the name between the two exclamation marks of a tag handle.
	inline bool fg_IsYamlWordChar(uch8 _Char)
	{
		return (_Char >= 'A' && _Char <= 'Z') || (_Char >= 'a' && _Char <= 'z') || (_Char >= '0' && _Char <= '9') || _Char == '-';
	}

	inline bool fg_IsNameChar(uch8 _Char)
	{
		return fg_IsYamlWordChar(_Char) || _Char == '_' || _Char == '.';
	}

	// A shorthand tag suffix excludes ! and flow indicators. Percent escapes are checked separately.
	inline bool fg_IsTagChar(uch8 _Char)
	{
		switch (_Char)
		{
		case '%':
		case '#':
		case ';':
		case '/':
		case '?':
		case ':':
		case '@':
		case '&':
		case '=':
		case '+':
		case '$':
		case '~':
		case '*':
		case '\'':
		case '(':
		case ')':
			return true;
		default: return fg_IsNameChar(_Char);
		}
	}

	// Verbatim tags and tag prefixes also admit ! and URI delimiters.
	inline bool fg_IsYamlUriChar(uch8 _Char)
	{
		return fg_IsTagChar(_Char) || _Char == '!' || _Char == ',' || _Char == '[' || _Char == ']';
	}

	// Decode %XX escapes after scanning the tag text so an escaped delimiter stays in the tag.
	template <typename tf_CParseContext>
	NStr::CStr fg_ParseYamlTagText(uch8 const * &o_pParse, tf_CParseContext &_Context, bool _bVerbatim)
	{
		auto pStart = o_pParse;
		bool bHasEscape = false;
		while (_bVerbatim ? fg_IsYamlUriChar(*o_pParse) : fg_IsTagChar(*o_pParse))
		{
			bHasEscape = bHasEscape || *o_pParse == '%';
			++o_pParse;
		}

		NStr::CStr Text;
		{
			NStr::CStr::CAppender Appender(Text);
			for (auto pText = pStart; pText != o_pParse; ++pText)
			{
				if (!bHasEscape)
				{
					Appender.f_AddString(reinterpret_cast<ch8 const *>(pText), o_pParse - pText);
					break;
				}

				if (*pText != '%')
				{
					Appender += *pText;
					continue;
				}

				if (!NStr::fg_CharIsHexNumber(pText[1]) || !NStr::fg_CharIsHexNumber(pText[2]))
					fg_ThrowYamlParseError(_Context, "Expected two hex digits after '%' in YAML tag or prefix", pText);

				uch8 Character = uch8(NJson::fg_JsonHexValue(pText[1]) * 16 + NJson::fg_JsonHexValue(pText[2]));
				if (!Character)
					fg_ThrowYamlParseError(_Context, "Null characters not supported in this implementation", pText);

				Appender += Character;
				pText += 2;
			}
		}

		return Text;
	}

	inline bool fg_IsYamlTagHandle(NStr::CStr const &_Text)
	{
		umint nLen = _Text.f_GetLen();
		if (!nLen || _Text[0] != '!' || _Text[nLen - 1] != '!')
			return false;

		for (umint iCharacter = 1; iCharacter + 1 < nLen; ++iCharacter)
		{
			if (!fg_IsYamlWordChar(uch8(_Text[iCharacter])))
				return false;
		}

		return true;
	}

	template <typename tf_CParseContext, typename tf_CComments>
	void fg_ParseYamlDirectives(uch8 const * &o_pParse, tf_CParseContext &_Context, tf_CComments &o_Comments)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		fg_EnsureYamlTagHandles(_Context);

		auto fAtDirective = [&]
			{
				return *pParse == '%' && fg_AtYamlLineStart(pParse, _Context.m_pStartParse);
			}
		;

		bool bHasDirectives = fAtDirective();
		bool bHasVersion = false;
		while (fAtDirective())
		{
			auto pDirectiveStart = pParse;
			++pParse;
			NStr::CStr Directive = fg_ParseYamlDirectiveToken(pParse);
			if (Directive.f_IsEmpty())
				fg_ThrowYamlParseError(_Context, "Expected a YAML directive name after '%'", pDirectiveStart);

			while (*pParse == ' ' || *pParse == '\t')
				++pParse;

			if (Directive == "TAG")
			{
				NStr::CStr Handle = fg_ParseYamlDirectiveToken(pParse);

				while (*pParse == ' ' || *pParse == '\t')
					++pParse;

				bool bValidPrefix = *pParse == '!' || fg_IsTagChar(*pParse);
				NStr::CStr Prefix = fg_ParseYamlTagText(pParse, _Context, true);

				if (!fg_IsYamlTagHandle(Handle) || !bValidPrefix)
					fg_ThrowYamlParseError(_Context, "Invalid YAML %TAG directive", pDirectiveStart);

				if (_Context.m_DocumentTagHandles.f_FindEqual(Handle))
					fg_ThrowYamlParseError(_Context, "YAML tag handle already declared by %TAG", pDirectiveStart);

				while (*pParse == ' ' || *pParse == '\t')
					++pParse;

				if (*pParse && *pParse != '#' && *pParse != '\r' && *pParse != '\n')
					fg_ThrowYamlParseError(_Context, "Invalid YAML %TAG directive", pDirectiveStart);

				_Context.m_TagHandles[Handle] = Prefix;
				_Context.m_DocumentTagHandles[Handle] = Prefix;
			}
			else if (Directive == "YAML")
			{
				NStr::CStr Version = fg_ParseYamlDirectiveToken(pParse);

				while (*pParse == ' ' || *pParse == '\t')
					++pParse;

				// Use the same schema for every 1.x version.
				bool bSupportedVersion = Version.f_StartsWith("1.") && Version.f_GetLen() > 2;
				for (umint iDigit = 2; iDigit < umint(Version.f_GetLen()); ++iDigit)
					bSupportedVersion = bSupportedVersion && NStr::fg_CharIsNumber(Version[iDigit]);

				if (!bSupportedVersion || (*pParse && *pParse != '#' && *pParse != '\r' && *pParse != '\n'))
					fg_ThrowYamlParseError(_Context, "Unsupported YAML directive", pDirectiveStart);

				if (bHasVersion)
					fg_ThrowYamlParseError(_Context, "Only one %YAML directive is allowed per document", pDirectiveStart);

				bHasVersion = true;
			}
			else
			{
				// An inline comment on an ignored directive can still become a leading comment on the document.
				while (*pParse && *pParse != '\r' && *pParse != '\n' && !fg_IsYamlCommentStart(pParse, _Context.m_pStartParse))
					++pParse;
			}

			fg_SkipYamlSeparation<false>(pParse, _Context, o_Comments);
		}

		if (bHasDirectives && !(fg_AtYamlLineStart(pParse, _Context.m_pStartParse) && fg_IsYamlDocumentMarker(pParse, '-')))
			fg_ThrowYamlParseError(_Context, "Expected '---' after YAML directives", pParse);
	}

	template <typename tf_CParseContext>
	void fg_ParseYamlDirectives(uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		CEmpty Comments;
		fg_ParseYamlDirectives(o_pParse, _Context, Comments);
	}

	// A space or tab before the mapping colon keeps it out of the alias name.
	inline bool fg_IsYamlAnchorChar(uch8 _Char)
	{
		return _Char > ' ' && _Char != 0x7f && _Char != ',' && _Char != '[' && _Char != ']' && _Char != '{' && _Char != '}';
	}

	// A flow delimiter can end a node whose only content is a tag or anchor.
	template <typename tf_CParseContext>
	inline_always void fg_CheckYamlPropertyEnd(uch8 const *_pParse, tf_CParseContext const &_Context)
	{
		if (!fg_IsYamlSeparation(*_pParse) && !(_Context.m_nFlowDepth > 0 && (*_pParse == ',' || *_pParse == ']' || *_pParse == '}')))
			fg_ThrowYamlParseError(_Context, "Expected white space after a YAML tag, anchor or alias", _pParse);
	}

	template <typename tf_CParseContext>
	void fg_EnsureYamlTagHandles(tf_CParseContext &_Context)
	{
		if (!_Context.m_TagHandles.f_FindEqual(NStr::gc_Str<"!">.m_Str))
			_Context.m_TagHandles[NStr::gc_Str<"!">.m_Str] = NStr::gc_Str<"!">.m_Str;

		if (!_Context.m_TagHandles.f_FindEqual(NStr::gc_Str<"!!">.m_Str))
			_Context.m_TagHandles[NStr::gc_Str<"!!">.m_Str] = "tag:yaml.org,2002:";
	}

	template <typename tf_CParseContext>
	NStr::CStr fg_ParseYamlAnchorName(uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		auto pStart = pParse;
		while (fg_IsYamlAnchorChar(*pParse))
			++pParse;

		NStr::CStr Name(reinterpret_cast<ch8 const *>(pStart), pParse - pStart);

		if (Name.f_IsEmpty())
			fg_ThrowYamlParseError(_Context, "Expected YAML name", pStart);

		fg_CheckYamlPropertyEnd(pParse, _Context);

		return Name;
	}

	constexpr umint gc_YamlCopiedNodeBytes = 64; // Round each byte count down separately when converting it to nodes.

	// Charge each use of a tag handle for the prefix it copies, just as an alias is charged for its expanded value.
	template <typename tf_CParseContext>
	NStr::CStr fg_ResolveYamlTag(tf_CParseContext &_Context, NStr::CStr const &_Handle, NStr::CStr const &_Suffix, uch8 const *_pStart)
	{
		auto *pPrefix = _Context.m_TagHandles.f_FindEqual(_Handle);
		if (!pPrefix)
			fg_ThrowYamlParseError(_Context, "Unknown YAML tag handle", _pStart);

		_Context.m_nAliasNodes += pPrefix->f_GetLen() / gc_YamlCopiedNodeBytes;
		if (_Context.m_nAliasNodes > _Context.m_nMaxAliasNodes)
			fg_ThrowYamlParseError(_Context, "YAML tag prefix exceeds the document expansion limit", _pStart);

		return *pPrefix + _Suffix;
	}

	template <typename tf_CParseContext>
	void fg_ParseYamlTag(uch8 const * &o_pParse, tf_CParseContext &_Context, NStr::CStr &o_Handle, NStr::CStr &o_Suffix, NStr::CStr &o_Resolved)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		auto pStart = pParse;
		DMibCheck(*pParse == '!');

		if (pParse[1] == '!')
		{
			o_Handle = NStr::gc_Str<"!!">.m_Str;
			pParse += 2;

			o_Suffix = fg_ParseYamlTagText(pParse, _Context, false);

			o_Resolved = fg_ResolveYamlTag(_Context, o_Handle, o_Suffix, pStart);
		}
		else if (pParse[1] == '<')
		{
			o_Handle = NStr::gc_Str<"!">.m_Str;

			pParse += 2;

			o_Suffix = fg_ParseYamlTagText(pParse, _Context, true);

			if (*pParse != '>')
				fg_ThrowYamlParseError(_Context, "Missing closing > for YAML verbatim tag", pStart);

			if (o_Suffix == NStr::gc_Str<"!">.m_Str)
				fg_ThrowYamlParseError(_Context, "Write the non-specific YAML tag as '!'", pStart);

			++pParse;
			o_Resolved = o_Suffix;
		}
		else
		{
			++pParse;
			auto pSuffixStart = pParse;

			while (fg_IsYamlWordChar(*pParse))
				++pParse;

			if (*pParse == '!')
			{
				o_Handle = {};

				{
					NStr::CStr::CAppender Appender(o_Handle);
					Appender += '!';
					Appender.f_AddString(reinterpret_cast<ch8 const *>(pSuffixStart), pParse - pSuffixStart);
					Appender += '!';
				}

				++pParse;

				o_Suffix = fg_ParseYamlTagText(pParse, _Context, false);

				o_Resolved = fg_ResolveYamlTag(_Context, o_Handle, o_Suffix, pStart);
			}
			else
			{
				o_Handle = NStr::gc_Str<"!">.m_Str;

				pParse = pSuffixStart;
				o_Suffix = fg_ParseYamlTagText(pParse, _Context, false);

				// A bare ! retains its non-specific meaning even if %TAG redefines the primary handle.
				if (pParse == pSuffixStart)
				{
					fg_CheckYamlPropertyEnd(pParse, _Context);

					o_Resolved = NStr::gc_Str<"!">.m_Str;

					return;
				}

				o_Resolved = fg_ResolveYamlTag(_Context, o_Handle, o_Suffix, pStart);
			}
		}

		if (o_Suffix.f_IsEmpty())
			fg_ThrowYamlParseError(_Context, "Expected YAML tag suffix", pStart);

		fg_CheckYamlPropertyEnd(pParse, _Context);
	}

	// Only decimal integers allow a sign. Hexadecimal and octal prefixes are case sensitive.
	inline bool fg_TryParseYamlInteger(NStr::CStr const &_Token, int64 &o_Value)
	{
		auto pStart = _Token.f_GetStr();
		constexpr uint64 c_MaxPositive = uint64(TCLimitsInt<int64>::mc_Max);

		if (pStart[0] == '0' && pStart[1] == 'x')
		{
			uint64 Value = 0;

			auto pParse = pStart + 2;
			if (!*pParse)
				return false;

			while (*pParse)
			{
				uint8 Digit;
				if (*pParse >= '0' && *pParse <= '9')
					Digit = *pParse - '0';
				else if (*pParse >= 'a' && *pParse <= 'f')
					Digit = 10 + *pParse - 'a';
				else if (*pParse >= 'A' && *pParse <= 'F')
					Digit = 10 + *pParse - 'A';
				else
					return false;

				if (Value > (c_MaxPositive - Digit) / 16)
					return false;

				Value = Value * 16 + Digit;
				++pParse;
			}

			o_Value = int64(Value);

			return true;
		}
		else if (pStart[0] == '0' && pStart[1] == 'o')
		{
			uint64 Value = 0;

			auto pParse = pStart + 2;
			if (!*pParse)
				return false;

			while (*pParse)
			{
				if (*pParse < '0' || *pParse > '7')
					return false;

				uint64 Digit = uint64(*pParse - '0');
				if (Value > (c_MaxPositive - Digit) / 8)
					return false;

				Value = Value * 8 + Digit;
				++pParse;
			}

			o_Value = int64(Value);

			return true;
		}

		auto pParse = pStart;
		bool bNegative = *pParse == '-';
		if (bNegative || *pParse == '+')
			++pParse;

		if (!*pParse)
			return false;

		constexpr uint64 c_MaxNegative = c_MaxPositive + 1;
		uint64 MaxValue = bNegative ? c_MaxNegative : c_MaxPositive;
		uint64 Value = 0;

		while (*pParse)
		{
			if (*pParse < '0' || *pParse > '9')
				return false;

			uint64 Digit = uint64(*pParse - '0');
			if (Value > (MaxValue - Digit) / 10)
				return false;

			Value = Value * 10 + Digit;
			++pParse;
		}

		if (bNegative)
		{
			if (Value == c_MaxNegative)
				o_Value = TCLimitsInt<int64>::mc_Min;
			else
				o_Value = -int64(Value);
		}
		else
			o_Value = int64(Value);

		return true;
	}

	// The caller must validate the decimal syntax before conversion.
	template <typename tf_CCharacter>
	inline_always fp64 fg_YamlDecimalToFloat(tf_CCharacter const *_pStart, tf_CCharacter const *_pEnd)
	{
		fp64 Value = 0.0;
		[[maybe_unused]] bool bParsed = NStr::fg_StrDecimalToFloat(_pStart, _pEnd, Value);
		DMibFastCheck(bParsed);

		return Value;
	}

	// Distinguish malformed integers from overflow so an explicit !!int can report either error.
	template <typename tf_CParseContext, typename tf_CValue>
	inline_never EYamlIntegerResult fg_StoreYamlInteger(tf_CValue &o_Value, NStr::CStr const &_Text)
	{
		int64 Value = 0;
		if (fg_TryParseYamlInteger(_Text, Value))
		{
			o_Value = Value;

			return EYamlIntegerResult::mc_Stored;
		}

		auto pDigits = reinterpret_cast<uch8 const *>(_Text.f_GetStr());
		auto pEnd = pDigits + _Text.f_GetLen();

		bool bNegative = *pDigits == '-';
		uint64 nDigitBits = 0;
		if (pDigits[0] == '0' && pDigits[1] == 'x')
			nDigitBits = 4;
		else if (pDigits[0] == '0' && pDigits[1] == 'o')
			nDigitBits = 3;

		if (nDigitBits)
			pDigits += 2;
		else if (bNegative || *pDigits == '+')
			++pDigits;

		if (pDigits == pEnd)
			return EYamlIntegerResult::mc_NotAnInteger;

		for (auto pDigit = pDigits; pDigit != pEnd; ++pDigit)
		{
			if (nDigitBits == 4 ? !NStr::fg_CharIsHexNumber(*pDigit) : (*pDigit < '0' || *pDigit > (nDigitBits ? '7' : '9')))
				return EYamlIntegerResult::mc_NotAnInteger;
		}

		if constexpr (tf_CParseContext::mc_bUnsignedIntegersAsSigned || tf_CParseContext::mc_bOutOfRangeIntegersAsFloat)
		{
			uint64 Magnitude = 0;
			uint64 nBeyondBits = 0;
			bool bNonZeroBeyond = false;
			bool bFitsUnsigned = true;
			if (nDigitBits)
			{
				for (auto pDigit = pDigits; pDigit != pEnd; ++pDigit)
				{
					// The omitted low bits supply the exponent adjustment and break ties when rounding to fp64.
					uint64 Digit = NJson::fg_JsonHexValue(*pDigit);
					if (!bFitsUnsigned || Magnitude > (TCLimitsInt<uint64>::mc_Max - Digit) >> nDigitBits)
					{
						bFitsUnsigned = false;
						nBeyondBits += nDigitBits;
						bNonZeroBeyond = bNonZeroBeyond || Digit != 0;
					}
					else
						Magnitude = (Magnitude << nDigitBits) + Digit;
				}
			}
			else
				bFitsUnsigned = NJson::fg_TryParseJsonDecimalMagnitude(pDigits, pEnd, Magnitude);

			if constexpr (tf_CParseContext::mc_bUnsignedIntegersAsSigned)
			{
				if (bFitsUnsigned && !bNegative)
				{
					o_Value = int64(Magnitude);

					return EYamlIntegerResult::mc_Stored;
				}
			}

			if constexpr (tf_CParseContext::mc_bOutOfRangeIntegersAsFloat)
			{
				fp64 Float = nDigitBits ? NJson::fg_JsonIntegerSignificandToFloat(Magnitude, bNonZeroBeyond, nBeyondBits) : fg_YamlDecimalToFloat(pDigits, pEnd);
				o_Value = bNegative ? -Float : Float;

				return EYamlIntegerResult::mc_Stored;
			}
		}

		return EYamlIntegerResult::mc_OutOfRange;
	}

	template <typename tf_CStr>
	void fg_GenerateYamlTagText(tf_CStr &o_String, NStr::CStr const &_Text, bool _bVerbatim, bool _bPrefix = false)
	{
		auto pStart = _Text.f_GetStr();
		auto pEnd = pStart + _Text.f_GetLen();
		for (auto pText = pStart; pText != pEnd; ++pText)
		{
			if (!*pText)
				DMibError("Null characters not supported in this implementation");

			// The first character of a prefix must be ! or a valid shorthand suffix character.
			auto Character = uch8(*pText);
			bool bUriCharacter = _bVerbatim && (!_bPrefix || pText != pStart || Character == '!');
			if ((bUriCharacter ? fg_IsYamlUriChar(Character) : fg_IsTagChar(Character)) && Character != '%')
				o_String += *pText;
			else
				o_String += typename tf_CStr::CString::CFormat("%{nfh,sf0,sj2}") << Character;
		}
	}

	// Parsing and quoting must agree on which plain scalars would change type.
	inline_always EYamlPlainKind fg_GetYamlPlainKind(ch8 const *_pText, umint _nLen)
	{
		// Match the lowercase, uppercase and initial-capital spellings only.
		auto fIs = [&](ch8 const *_pWord) inline_always_lambda
			{
				bool bUpperRest = _pText[1] < 'a';
				if (bUpperRest && _pText[0] >= 'a')
					return false;

				for (umint iCharacter = 1; iCharacter < _nLen; ++iCharacter)
				{
					if (_pText[iCharacter] != (bUpperRest ? ch8(_pWord[iCharacter] - ('a' - 'A')) : _pWord[iCharacter]))
						return false;
				}

				return true;
			}
		;

		if (!_nLen)
			return EYamlPlainKind::mc_Null;

		switch (_pText[0])
		{
		case '~': return _nLen == 1 ? EYamlPlainKind::mc_Null : EYamlPlainKind::mc_String;
		case 'n':
		case 'N':
			return _nLen == 4 && fIs("null") ? EYamlPlainKind::mc_Null : EYamlPlainKind::mc_String;
		case 't':
		case 'T':
			return _nLen == 4 && fIs("true") ? EYamlPlainKind::mc_True : EYamlPlainKind::mc_String;
		case 'f':
		case 'F':
			return _nLen == 5 && fIs("false") ? EYamlPlainKind::mc_False : EYamlPlainKind::mc_String;
		case '+':
		case '-':
		case '.':
			break;
		default:
			if (_pText[0] < '0' || _pText[0] > '9')
				return EYamlPlainKind::mc_String;
			break;
		}

		auto pEnd = _pText + _nLen;
		auto pParse = _pText;
		bool bNegative = *pParse == '-';
		if (bNegative || *pParse == '+')
			++pParse;

		umint nDigits = 0;
		for (; pParse != pEnd && *pParse >= '0' && *pParse <= '9'; ++pParse)
			++nDigits;

		if (pParse == pEnd)
			return nDigits ? EYamlPlainKind::mc_Integer : EYamlPlainKind::mc_String;

		if (*pParse == '.')
		{
			++pParse;
			if (!nDigits && pEnd - pParse == 3)
			{
				for (auto pInfinity : {"inf", "Inf", "INF"})
				{
					if (NStr::fg_StrCmp(pParse, pInfinity, 3) == 0)
						return bNegative ? EYamlPlainKind::mc_NegativeInfinity : EYamlPlainKind::mc_Infinity;
				}

				for (auto pNaN : {"nan", "NaN", "NAN"})
				{
					if (_nLen == 4 && NStr::fg_StrCmp(pParse, pNaN, 3) == 0)
						return EYamlPlainKind::mc_NaN;
				}
			}

			for (; pParse != pEnd && *pParse >= '0' && *pParse <= '9'; ++pParse)
				++nDigits;
		}

		if (nDigits && pParse != pEnd && (*pParse == 'e' || *pParse == 'E'))
		{
			++pParse;
			if (pParse != pEnd && (*pParse == '+' || *pParse == '-'))
				++pParse;

			for (nDigits = 0; pParse != pEnd && *pParse >= '0' && *pParse <= '9'; ++pParse)
				++nDigits;
		}

		if (nDigits && pParse == pEnd)
			return EYamlPlainKind::mc_Float;

		if (_nLen <= 2 || _pText[0] != '0' || (_pText[1] != 'x' && _pText[1] != 'o'))
			return EYamlPlainKind::mc_String;

		for (pParse = _pText + 2; pParse != pEnd; ++pParse)
		{
			if (_pText[1] == 'x' ? !NStr::fg_CharIsHexNumber(*pParse) : (*pParse < '0' || *pParse > '7'))
				return EYamlPlainKind::mc_String;
		}

		return EYamlPlainKind::mc_PrefixedInteger;
	}

	constexpr umint gc_YamlCoreTagPrefixLen = 18; // tag:yaml.org,2002:
	inline constexpr auto &gc_YamlUndefinedTag = NStr::gc_Str<"!undefined">; // An empty plain value with this tag denotes undefined only with EJsonDialectFlag_AllowUndefined.
	constexpr umint gc_YamlIntegerMaxLen = 20; // -9223372036854775808

	// These resolved names select built-in types and cannot name EJSON user types.
	inline bool fg_IsYamlCoreSchemaTag(NStr::CStr const &_Tag)
	{
		if (!_Tag.f_StartsWith("tag:yaml.org,2002:"))
			return false;

		auto pName = _Tag.f_GetStr() + gc_YamlCoreTagPrefixLen;
		for (auto pCoreName : {"str", "int", "float", "bool", "null", "seq", "map", "binary", "timestamp"})
		{
			if (NStr::fg_StrCmp(pName, pCoreName) == 0)
				return true;
		}

		return false;
	}

	template <typename tf_CStr>
	void fg_FormatYamlTimestamp(tf_CStr &o_String, NTime::CTime const &_Time);
}
