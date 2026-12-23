// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	// An escaped break suppresses the folding space. Each intervening blank line still contributes a line feed.
	template <EYamlQuotedLines tf_Lines, typename tf_CAppender, typename tf_CParseContext>
	inline_never void fg_FoldYamlQuotedLineBreak(tf_CAppender &o_Appender, uch8 const * &o_pParse, tf_CParseContext &_Context, bool _bEscapedLineBreak = false)
	{
		if constexpr (tf_Lines == EYamlQuotedLines::mc_One)
			fg_ThrowYamlParseError(_Context, "An implicit YAML key must fit on one line", o_pParse);

		umint nEmptyLines = fg_SkipYamlFlowLineBreak<EYamlFlowText::mc_Quoted>(o_pParse, _Context);

		if (nEmptyLines == 0 && !_bEscapedLineBreak)
			o_Appender += ' ';

		for (umint iEmptyLine = 0; iEmptyLine < nEmptyLines; ++iEmptyLine)
			o_Appender += '\n';
	}

	inline uch8 const *fg_TrimYamlLineEnd(uch8 const *_pStart, uch8 const *_pEnd)
	{
		while (_pEnd > _pStart && (_pEnd[-1] == ' ' || _pEnd[-1] == '\t'))
			--_pEnd;

		return _pEnd;
	}

	template <EYamlQuotedLines tf_Lines = EYamlQuotedLines::mc_Any, typename tf_CParseContext>
	void fg_ParseYamlSingleQuotedScalar(NStr::CStr &o_String, uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		NStr::CStr::CAppender Appender(o_String);

		++pParse;
		while (*pParse)
		{
			auto pStart = pParse;
			while (*pParse && *pParse != '\'' && *pParse != '\r' && *pParse != '\n')
				++pParse;

			if (*pParse == '\'')
			{
				Appender.f_AddString(reinterpret_cast<ch8 const *>(pStart), pParse - pStart);

				if (pParse[1] == '\'')
				{
					Appender += '\'';
					pParse += 2;

					continue;
				}

				++pParse;
				fg_PassYamlQuotedScalar(_Context, o_pParse, pParse);

				return;
			}

			if (*pParse)
			{
				Appender.f_AddString(reinterpret_cast<ch8 const *>(pStart), fg_TrimYamlLineEnd(pStart, pParse) - pStart);
				fg_FoldYamlQuotedLineBreak<tf_Lines>(Appender, pParse, _Context);
			}
		}

		fg_ThrowYamlParseError(_Context, "Missing closing quote for YAML scalar", pParse);
	}

	// This lookahead can skip an escaped line feed in double quotes. The parser rejects that line break when reading an implicit block key.
	inline bool fg_YamlQuotedScalarStartsCompactMapping(uch8 const *_pParse, uch8 _Quote)
	{
		++_pParse;
		while (*_pParse && *_pParse != '\r' && *_pParse != '\n')
		{
			if (*_pParse == _Quote)
			{
				if (_Quote == '\'' && _pParse[1] == '\'')
				{
					_pParse += 2;
					continue;
				}

				++_pParse;

				while (*_pParse == ' ' || *_pParse == '\t')
					++_pParse;

				return *_pParse == ':' && fg_IsYamlSeparation(_pParse[1]);
			}

			if (_Quote == '"' && *_pParse == '\\' && _pParse[1])
				_pParse += 2;
			else
				++_pParse;
		}

		return false;
	}

	template <EYamlQuotedLines tf_Lines = EYamlQuotedLines::mc_Any, typename tf_CParseContext>
	void fg_ParseYamlDoubleQuotedScalar(NStr::CStr &o_String, uch8 const * &o_pParse, tf_CParseContext &_Context)
	{
		auto pParse = o_pParse;
		auto UpdateParse = g_OnScopeExit / [&]
			{
				o_pParse = pParse;
			}
		;

		NStr::CStr::CAppender Appender(o_String);

		auto fAppendChar = [&](uch8 _Character)
			{
				Appender += _Character;
			}
		;

		auto fAppendNull = [&](uch8 const *_pLocation)
			{
				if constexpr (tf_CParseContext::mc_bConvertNullToSpace)
					fAppendChar(' ');
				else
					fg_ThrowYamlParseError(_Context, "Null characters not supported in this implementation", _pLocation);
			}
		;

		auto fParseHex = [&](umint _Digits) -> uint32
			{
				uint32 Value = 0;
				for (umint iDigit = 0; iDigit < _Digits; ++iDigit)
				{
					uint32 Digit = 0;

					if (*pParse >= '0' && *pParse <= '9')
						Digit = *pParse - '0';
					else if (*pParse >= 'a' && *pParse <= 'f')
						Digit = *pParse - 'a' + 10;
					else if (*pParse >= 'A' && *pParse <= 'F')
						Digit = *pParse - 'A' + 10;
					else
						fg_ThrowYamlParseError(_Context, "Invalid YAML hex escape", pParse);

					Value = Value * 16 + Digit;

					++pParse;
				}

				return Value;
			}
		;

		auto fAppendCodepoint = [&](uint32 _Codepoint)
			{
				if (_Codepoint > 0x10ffff || (_Codepoint >= 0xd800 && _Codepoint <= 0xdfff))
					fg_ThrowYamlParseError(_Context, "Invalid YAML Unicode escape", pParse);

				if (!_Codepoint)
				{
					fAppendNull(pParse);
					return;
				}

				Appender.f_AddUnicodeChar(ch32(_Codepoint));
			}
		;

		++pParse;
		while (*pParse)
		{
			auto pStart = pParse;
			while (*pParse && *pParse != '"' && *pParse != '\\' && *pParse != '\r' && *pParse != '\n')
				++pParse;

			if (*pParse == '\r' || *pParse == '\n')
			{
				Appender.f_AddString(reinterpret_cast<ch8 const *>(pStart), fg_TrimYamlLineEnd(pStart, pParse) - pStart);
				fg_FoldYamlQuotedLineBreak<tf_Lines>(Appender, pParse, _Context);

				continue;
			}

			Appender.f_AddString(reinterpret_cast<ch8 const *>(pStart), pParse - pStart);

			if (*pParse == '"')
			{
				++pParse;
				fg_PassYamlQuotedScalar(_Context, o_pParse, pParse);

				return;
			}

			if (*pParse == '\\')
			{
				++pParse;
				if (*pParse == '\r' || *pParse == '\n')
				{
					fg_FoldYamlQuotedLineBreak<tf_Lines>(Appender, pParse, _Context, true);
					continue;
				}

				switch (*pParse)
				{
				case '0': fAppendNull(pParse); break;
				case 'a': fAppendChar('\a'); break;
				case 'b': fAppendChar('\b'); break;
				case 'e': fAppendChar(0x1b); break;
				case ' ': fAppendChar(' '); break;
				case 't': fAppendChar('\t'); break;
				case '\t': fAppendChar('\t'); break;
				case 'n': fAppendChar('\n'); break;
				case 'v': fAppendChar('\v'); break;
				case 'f': fAppendChar('\f'); break;
				case 'r': fAppendChar('\r'); break;
				case '"': fAppendChar('"'); break;
				case '/': fAppendChar('/'); break;
				case '\\': fAppendChar('\\'); break;
				case 'N': fAppendCodepoint(0x85); break;
				case '_': fAppendCodepoint(0xa0); break;
				case 'L': fAppendCodepoint(0x2028); break;
				case 'P': fAppendCodepoint(0x2029); break;
				case 'x':
					++pParse;
					fAppendCodepoint(fParseHex(2));
					continue;
				case 'u':
					{
						++pParse;
						auto Codepoint = fParseHex(4);
						if (Codepoint >= 0xd800 && Codepoint <= 0xdbff)
						{
							if (pParse[0] != '\\' || pParse[1] != 'u')
								fg_ThrowYamlParseError(_Context, "Missing YAML low surrogate escape", pParse);
							pParse += 2;
							auto Low = fParseHex(4);
							if (Low < 0xdc00 || Low > 0xdfff)
								fg_ThrowYamlParseError(_Context, "Invalid YAML low surrogate escape", pParse);
							Codepoint = 0x10000 + ((Codepoint - 0xd800) << 10) + (Low - 0xdc00);
						}
						else if (Codepoint >= 0xdc00 && Codepoint <= 0xdfff)
							fg_ThrowYamlParseError(_Context, "Unexpected YAML low surrogate escape", pParse);
						fAppendCodepoint(Codepoint);
						continue;
					}
				case 'U':
					++pParse;
					fAppendCodepoint(fParseHex(8));
					continue;
				default: fg_ThrowYamlParseError(_Context, "Unsupported YAML escape", pParse);
				}

				++pParse;

				continue;
			}
		}

		fg_ThrowYamlParseError(_Context, "Missing closing quote for YAML scalar", pParse);
	}

	// Keep untagged hexadecimal and octal keys as strings. An alias used as a value resolves the same text numerically.
	template <typename tf_CValue, typename tf_CToken, typename tf_CParseContext>
	void fg_SetYamlPlainScalar(tf_CValue &o_Value, tf_CToken const &_Token, tf_CParseContext const &_Context, uch8 const *_pLocation, bool _bMappingKey)
	{
		auto pToken = _Token.f_GetStr();
		umint nTokenLen = _Token.f_GetLen();
		switch (auto Kind = fg_GetYamlPlainKind(pToken, nTokenLen))
		{
		case EYamlPlainKind::mc_String: o_Value = _Token; break;
		case EYamlPlainKind::mc_Null: o_Value = nullptr; break;
		case EYamlPlainKind::mc_True: o_Value = true; break;
		case EYamlPlainKind::mc_False: o_Value = false; break;
		case EYamlPlainKind::mc_Integer:
		case EYamlPlainKind::mc_PrefixedInteger:
			if (Kind == EYamlPlainKind::mc_PrefixedInteger && _bMappingKey)
				o_Value = _Token;
			else if (fg_StoreYamlInteger<tf_CParseContext>(o_Value, _Token) != EYamlIntegerResult::mc_Stored)
				fg_ThrowYamlParseError(_Context, "YAML integer out of range", _pLocation);
			break;
		case EYamlPlainKind::mc_Float: o_Value = fg_YamlDecimalToFloat(pToken, pToken + nTokenLen); break;
		case EYamlPlainKind::mc_Infinity: o_Value = fp64::fs_Inf(); break;
		case EYamlPlainKind::mc_NegativeInfinity: o_Value = -fp64::fs_Inf(); break;
		case EYamlPlainKind::mc_NaN: o_Value = fp64::fs_QNan(); break;
		}
	}

	// Core tags resolve the original text directly. For a custom EJSON tag, resolve a plain payload before wrapping it in the user type.
	template <typename tf_CValue, typename tf_CParseContext>
	inline_never auto fg_SetYamlTaggedScalar
		(
			tf_CValue &o_Value
			, NStr::CStr const &_Text
			, EYamlScalarStyle _Style
			, NStr::CStr const &_TagResolved
			, tf_CParseContext const &_Context
			, uch8 const *_pLocation
			, bool _bMappingKey
		)
		-> void
	{
		if (!fg_IsYamlCoreSchemaTag(_TagResolved))
		{
			bool bEmpty = _Text.f_IsEmpty() && _Style == EYamlScalarStyle_Plain;
			if (bEmpty && !_bMappingKey && (_Context.m_Flags & EJsonDialectFlag_AllowUndefined) && _TagResolved == gc_YamlUndefinedTag.m_Str)
			{
				o_Value = tf_CValue();

				return;
			}

			// A bare ! suppresses implicit scalar resolution.
			bool bNonSpecific = _TagResolved == NStr::gc_Str<"!">.m_Str;
			if (_Style == EYamlScalarStyle_Plain && !bNonSpecific && !_bMappingKey)
				fg_SetYamlPlainScalar(o_Value, _Text, _Context, _pLocation, false);
			else
				o_Value = _Text;

			if (!bNonSpecific && !_bMappingKey)
			{
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
					o_Value.f_Yaml().f_SetScalarStyle(_Style);

				fg_SetYamlUserType(o_Value, _TagResolved);
			}

			return;
		}

		auto const &Name = _TagResolved.f_Extract(gc_YamlCoreTagPrefixLen);
		if (Name == "str")
			o_Value = _Text;
		else if (Name == "int")
		{
			auto Result = fg_StoreYamlInteger<tf_CParseContext>(o_Value, _Text);
			if (Result == EYamlIntegerResult::mc_OutOfRange)
				fg_ThrowYamlParseError(_Context, "YAML integer out of range", _pLocation);

			if (Result != EYamlIntegerResult::mc_Stored)
				DMibError("Invalid YAML !!int scalar");
		}
		else if (Name == "float")
		{
			switch (fg_GetYamlPlainKind(_Text.f_GetStr(), _Text.f_GetLen()))
			{
			case EYamlPlainKind::mc_Integer:
			case EYamlPlainKind::mc_Float:
				o_Value = fg_YamlDecimalToFloat(_Text.f_GetStr(), _Text.f_GetStr() + _Text.f_GetLen());
				break;
			case EYamlPlainKind::mc_Infinity: o_Value = fp64::fs_Inf(); break;
			case EYamlPlainKind::mc_NegativeInfinity: o_Value = -fp64::fs_Inf(); break;
			case EYamlPlainKind::mc_NaN: o_Value = fp64::fs_QNan(); break;
			default: DMibError("Invalid YAML !!float scalar"); break;
			}
		}
		else if (Name == "bool")
		{
			auto Kind = fg_GetYamlPlainKind(_Text.f_GetStr(), _Text.f_GetLen());
			if (Kind != EYamlPlainKind::mc_True && Kind != EYamlPlainKind::mc_False)
				DMibError("Invalid YAML !!bool scalar");

			o_Value = Kind == EYamlPlainKind::mc_True;
		}
		else if (Name == "null")
		{
			if (fg_GetYamlPlainKind(_Text.f_GetStr(), _Text.f_GetLen()) != EYamlPlainKind::mc_Null)
				DMibError("Invalid YAML !!null scalar");

			o_Value = nullptr;
		}
		else if (Name == "binary")
		{
			if constexpr
			(
				requires
				{
					o_Value.f_Binary();
				}
			)
			{
				NStr::CStr Compact;
				{
					NStr::CStr::CAppender Appender(Compact);
					for (auto pRawScalarScan = _Text.f_GetStr(); *pRawScalarScan;)
					{
						while (*pRawScalarScan == ' ' || *pRawScalarScan == '\t' || *pRawScalarScan == '\r' || *pRawScalarScan == '\n')
							++pRawScalarScan;

						auto pRangeStart = pRawScalarScan;
						while (*pRawScalarScan && *pRawScalarScan != ' ' && *pRawScalarScan != '\t' && *pRawScalarScan != '\r' && *pRawScalarScan != '\n')
							++pRawScalarScan;

						Appender.f_AddString(pRangeStart, pRawScalarScan - pRangeStart);
					}
				}

				NContainer::CByteVector Binary;
				fg_Base64Decode(Compact, Binary);

				o_Value.f_SetEType(EEJsonType_Binary);
				o_Value.f_Binary() = fg_Move(Binary);
			}
			else
				o_Value = _Text;
		}
		else if (Name == "timestamp")
		{
			if constexpr
			(
				requires
				{
					o_Value.f_Date();
				}
			)
			{
				o_Value.f_SetEType(EEJsonType_Date);

				if (fg_GetYamlPlainKind(_Text.f_GetStr(), _Text.f_GetLen()) == EYamlPlainKind::mc_Null)
					o_Value.f_Date() = NTime::CTime();
				else
					o_Value.f_Date() = fg_ParseYamlTimestamp(_Text);
			}
			else
				o_Value = _Text;
		}
		else if (Name == "seq")
			DMibError("YAML !!seq tag requires a sequence");
		else
			DMibError("YAML !!map tag requires a mapping");
	}

	template <typename tf_CValue, typename tf_CText, typename tf_CParseContext>
	inline_always auto fg_SetYamlScalar
		(
			tf_CValue &o_Value
			, tf_CText &&_Text
			, EYamlScalarStyle _Style
			, NStr::CStr const &_TagResolved
			, tf_CParseContext const &_Context
			, uch8 const *_pLocation
			, bool _bMappingKey
		)
		-> void
	{
		bool bEmpty = _Text.f_IsEmpty();
		bool bPlain = _Style == EYamlScalarStyle_Plain;
		if (!_TagResolved.f_IsEmpty())
			fg_SetYamlTaggedScalar(o_Value, NStr::CStr(_Text), _Style, _TagResolved, _Context, _pLocation, _bMappingKey);
		else if (bPlain)
			fg_SetYamlPlainScalar(o_Value, _Text, _Context, _pLocation, _bMappingKey);
		else
			o_Value = fg_Forward<tf_CText>(_Text);

		if constexpr (tf_CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (!bPlain || !bEmpty)
				o_Value.f_Yaml().f_SetScalarStyle(_Style);
		}
	}

	template <typename tf_CValue>
	inline_never void fg_ApplyYamlCollectionTag(tf_CValue &o_Value, NStr::CStr const &_TagResolved)
	{
		// A bare ! leaves the collection type unchanged.
		if (_TagResolved == NStr::gc_Str<"!">.m_Str)
			return;

		if (!fg_IsYamlCoreSchemaTag(_TagResolved))
			fg_SetYamlUserType(o_Value, _TagResolved);
		else if (_TagResolved == "tag:yaml.org,2002:seq")
		{
			if (!o_Value.f_IsArray())
				DMibError("YAML !!seq tag requires a sequence");
		}
		else if (_TagResolved == "tag:yaml.org,2002:map")
		{
			if (!o_Value.f_IsObject())
				DMibError("YAML !!map tag requires a mapping");
		}
		else
			DMibError("YAML scalar tag requires a scalar value");
	}

	template <typename tf_CValue>
	TCYamlAnchor<tf_CValue> *fg_FindAnchor(TCYamlAnchors<tf_CValue> &_Anchors, NStr::CStr const &_Name)
	{
		auto *pIndex = _Anchors.m_LastByName.f_FindEqual(_Name);

		return pIndex ? &_Anchors.m_Anchors[*pIndex] : nullptr;
	}

	template <typename tf_CValue>
	TCYamlAnchor<tf_CValue> &fg_AddAnchor(TCYamlAnchors<tf_CValue> &_Anchors, NStr::CStr const &_Name)
	{
		_Anchors.m_LastByName[_Name] = _Anchors.m_Anchors.f_GetLen();

		auto &Anchor = _Anchors.m_Anchors.f_Insert();
		Anchor.m_bOpen = true;

		return Anchor;
	}

	// Include metadata on both keys and values in the alias expansion limit.
	template <typename tf_CYaml>
	umint fg_GetYamlMetadataBytes(tf_CYaml const &_Yaml)
	{
		auto const &pStrings = _Yaml.f_MetadataSlots().m_pStringMetadata;
		if (!pStrings)
			return 0;

		umint nBytes = pStrings->m_AnchorName.f_GetLen() + pStrings->m_AliasName.f_GetLen();
		nBytes += pStrings->m_TagHandle.f_GetLen() + pStrings->m_TagSuffix.f_GetLen() + pStrings->m_TagResolved.f_GetLen();
		nBytes += pStrings->m_LeadingComment.f_GetLen() + pStrings->m_LineComment.f_GetLen();

		if constexpr
		(
			requires
			{
				pStrings->m_TrailingComment;
			}
		)
		{
			nBytes += pStrings->m_TrailingComment.f_GetLen();
		}

		return nBytes;
	}

	// The caller rejects any count above _nMax, so an over-limit count can omit the rest of the subtree.
	template <typename tf_CValue>
	void fg_CountYamlNodes(tf_CValue const &_Value, umint &o_nNodes, umint _nMax)
	{
		++o_nNodes;
		if constexpr (tf_CValue::mc_bPreserveYamlMetadata)
			o_nNodes += fg_GetYamlMetadataBytes(_Value.f_Yaml()) / gc_YamlCopiedNodeBytes;

		if (o_nNodes > _nMax)
			return;

		if (_Value.f_IsString())
		{
			o_nNodes += _Value.f_String().f_GetLen() / gc_YamlCopiedNodeBytes;

			return;
		}

		if constexpr
		(
			requires
			{
				_Value.f_IsUserType();
			}
		)
		{
			if (_Value.f_IsUserType())
			{
				o_nNodes += _Value.f_UserType().m_Type.f_GetLen() / gc_YamlCopiedNodeBytes;
				fg_CountYamlNodes(_Value.f_UserType().m_Value, o_nNodes, _nMax);

				return;
			}

			if (_Value.f_IsBinary())
			{
				o_nNodes += _Value.f_Binary().f_GetLen() / gc_YamlCopiedNodeBytes;

				return;
			}
		}

		if (_Value.f_IsObject())
		{
			for (auto const &Child : _Value.f_Object())
			{
				o_nNodes += Child.f_Name().f_GetLen() / gc_YamlCopiedNodeBytes;
				if constexpr (tf_CValue::mc_bPreserveYamlMetadata)
					o_nNodes += fg_GetYamlMetadataBytes(Child.f_KeyYaml()) / gc_YamlCopiedNodeBytes;

				fg_CountYamlNodes(Child.f_Value(), o_nNodes, _nMax);
				if (o_nNodes > _nMax)
					return;
			}
		}
		else if (_Value.f_IsArray())
		{
			for (auto const &Child : _Value.f_Array())
			{
				fg_CountYamlNodes(Child, o_nNodes, _nMax);
				if (o_nNodes > _nMax)
					return;
			}
		}
	}

	template <typename tf_CValue>
	void fg_SetYamlKeyAnchor(TCYamlAnchor<tf_CValue> &o_Anchor, NStr::CStr const &_Text, EYamlScalarStyle _Style, NStr::CStr const &_TagResolved)
	{
		o_Anchor.m_Value = _Text;
		o_Anchor.m_bKeyText = true;
		o_Anchor.m_KeyStyle = _Style;
		o_Anchor.m_KeyTagResolved = _TagResolved;
		o_Anchor.m_bOpen = false;
	}

	template <typename tf_CParseContext>
	inline_always void fg_CheckYamlAliasNodes(tf_CParseContext &_Context, uch8 const *_pLocation)
	{
		if (_Context.m_nAliasNodes > _Context.m_nMaxAliasNodes)
			fg_ThrowYamlParseError(_Context, "YAML alias exceeds the document expansion limit", _pLocation);
	}

	template <typename tf_CValue, typename tf_CParseContext>
	void fg_SetYamlAliasValue(tf_CValue &o_Value, TCYamlAnchor<tf_CValue> const &_Anchor, tf_CParseContext &_Context, uch8 const *_pLocation, bool _bMappingKey)
	{
		// An alias can exceed the nesting limit even when both the anchor and the alias are shallow in the source.
		fg_CheckYamlDepth(_Context, _Anchor.m_nDepth, _pLocation);

		bool bResolveKey = _Anchor.m_bKeyText && !_bMappingKey;
		if (bResolveKey)
			_Context.m_nAliasNodes += 1 + (_Anchor.m_Value.f_String().f_GetLen() + _Anchor.m_KeyTagResolved.f_GetLen()) / gc_YamlCopiedNodeBytes;
		else
			fg_CountYamlNodes(_Anchor.m_Value, _Context.m_nAliasNodes, _Context.m_nMaxAliasNodes);

		fg_CheckYamlAliasNodes(_Context, _pLocation);

		if (bResolveKey)
			fg_SetYamlScalar(o_Value, _Anchor.m_Value.f_String(), _Anchor.m_KeyStyle, _Anchor.m_KeyTagResolved, _Context, _pLocation, false);
		else
			o_Value = _Anchor.m_Value;
	}
}
