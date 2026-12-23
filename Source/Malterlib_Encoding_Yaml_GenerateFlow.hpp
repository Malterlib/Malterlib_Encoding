// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename tf_CStr, typename tf_CValue>
	void fg_GenerateYamlSingleQuotedString(tf_CStr &o_String, tf_CValue const &_Value)
	{
		o_String += '\'';

		auto pValueScan = _Value.f_GetStr();
		auto pValueEnd = pValueScan + _Value.f_GetLen();
		while (pValueScan != pValueEnd)
		{
			auto pValueRangeStart = pValueScan;
			while (pValueScan != pValueEnd && *pValueScan && *pValueScan != '\'')
				++pValueScan;

			o_String.f_AddString(pValueRangeStart, pValueScan - pValueRangeStart);

			if (pValueScan == pValueEnd)
				break;

			DMibFastCheck(*pValueScan != 0); // Null characters not supported in this implementation

			if (*pValueScan == '\'')
			{
				o_String += "''";
				++pValueScan;
			}
		}

		o_String += '\'';
	}

	inline bool fg_IsYamlPrintable(NStr::CStr const &_Text)
	{
		auto pText = reinterpret_cast<uch8 const *>(_Text.f_GetStr());
		auto pEnd = pText + _Text.f_GetLen();

		return fg_FindYamlUnprintable(pText, pEnd) == pEnd;
	}

	template <typename tf_CValue>
	inline bool fg_IsYamlSingleQuotedSafe(tf_CValue const &_Value)
	{
		auto pValue = _Value.f_GetStr();
		auto pValueEnd = pValue + _Value.f_GetLen();
		for (; pValue != pValueEnd; ++pValue)
		{
			if (uch8(*pValue) < 0x20)
				return false;
		}

		return fg_IsYamlPrintable(_Value);
	}

	template <typename tf_CStr, typename tf_CValue>
	void fg_GenerateYamlQuotedString(tf_CStr &o_String, tf_CValue const &_Value)
	{
		o_String += '"';

		auto pValue = _Value.f_GetStr();
		auto pValueEnd = pValue + _Value.f_GetLen();
		while (pValue != pValueEnd)
		{
			// An invalid UTF-8 byte has no Unicode escape. Preserve it inside quotes as the JSON writer does.
			auto pValueRangeStart = pValue;
			umint nBytes = 1;
			smint Unprintable = -1;
			for (; pValue != pValueEnd; pValue += nBytes)
			{
				nBytes = 1;
				if (!gc_YamlDoubleQuotedStops.m_rContains[uch8(*pValue)])
					continue;

				Unprintable = fg_GetYamlUnprintable(pValue, nBytes);
				if (uch8(*pValue) < 0x80 || (Unprintable >= 0 && Unprintable != gc_YamlInvalidText))
					break;
			}

			o_String.f_AddString(pValueRangeStart, pValue - pValueRangeStart);

			if (pValue == pValueEnd)
				break;

			switch (*pValue)
			{
			case '\0': DMibError("Null characters not supported in this implementation");
			case '\a': o_String += "\\a"; break;
			case '\b': o_String += "\\b"; break;
			case '"': o_String += "\\\""; break;
			case '\\': o_String += "\\\\"; break;
			case '\n': o_String += "\\n"; break;
			case '\r': o_String += "\\r"; break;
			case '\t': o_String += "\\t"; break;
			case '\v': o_String += "\\v"; break;
			case '\f': o_String += "\\f"; break;
			default:
				if (Unprintable > 0xff)
					o_String += typename tf_CStr::CString::CFormat("\\u{nfh,sf0,sj4}") << uint32(Unprintable);
				else
					o_String += typename tf_CStr::CString::CFormat("\\x{nfh,sf0,sj2}") << uint32(Unprintable);
				break;
			}

			pValue += nBytes;
		}

		o_String += '"';
	}

	// Return the end of the non-ASCII run, or null if a character requires quoting.
	inline_never inline ch8 const *fg_SkipYamlNonASCII(ch8 const *_pText)
	{
		auto pText = _pText;
		while (uch8(*pText) >= 0x80)
		{
			umint nBytes = 0;
			if (fg_GetYamlUnprintable(pText, nBytes) >= 0)
				return nullptr;

			pText += nBytes;
		}

		return pText;
	}

	// Check syntax in both block and flow contexts. Untagged strings also need a check for implicit type conversion.
	inline bool fg_IsYamlPlainSyntaxSafe(NStr::CStr const &_Value)
	{
		auto pValue = _Value.f_GetStr();
		auto Length = _Value.f_GetLen();

		if (!Length)
			return false;

		if (pValue[0] == ' ' || pValue[0] == '\t' || pValue[Length - 1] == ' ' || pValue[Length - 1] == '\t')
			return false;

		auto fIsMarker = [&]
			{
				return Length >= 3 && pValue[1] == pValue[0] && pValue[2] == pValue[0] && fg_IsYamlSeparation(uch8(pValue[3]));
			}
		;

		switch (pValue[0])
		{
		case ',':
		case '[':
		case ']':
		case '{':
		case '}':
		case '&':
		case '*':
		case '!':
		case '|':
		case '>':
		case '\'':
		case '"':
		case '%':
		case '@':
		case '`':
		case '#':
			return false;
		case '-':
		case '?':
		case ':':
			if (Length == 1 || fg_IsYamlSeparation(uch8(pValue[1])) || (pValue[0] == '-' && fIsMarker()))
				return false;
			break;
		case '.':
			if (fIsMarker())
				return false;
			break;
		}

		for (auto pValueScan = pValue;; ++pValueScan)
		{
			while (!gc_YamlPlainTextStops.m_rContains[uch8(*pValueScan)])
				++pValueScan;

			switch (*pValueScan)
			{
			case 0: return pValueScan == pValue + Length; // Route embedded nulls to the quoted writer for error reporting.
			case ':':
				if (fg_IsYamlSeparation(uch8(pValueScan[1])))
					return false;
				break;
			case ' ':
				if (pValueScan[1] == '#')
					return false;
				break;
			default:
				if (uch8(*pValueScan) < 0x80)
					return false;

				pValueScan = fg_SkipYamlNonASCII(pValueScan);
				if (!pValueScan)
					return false;

				--pValueScan;

				break;
			}
		}
	}

	inline bool fg_IsYamlPlainSafe(NStr::CStr const &_Value)
	{
		return fg_IsYamlPlainSyntaxSafe(_Value) && fg_GetYamlPlainKind(_Value.f_GetStr(), _Value.f_GetLen()) == EYamlPlainKind::mc_String;
	}

	template <typename tf_CJson>
	inline_always bool fg_HasYamlStringMetadata(tf_CJson const &_Value)
	{
		return bool(_Value.f_Yaml().f_MetadataSlots().m_pStringMetadata);
	}

	template <typename tf_CObjectEntry>
	inline_always bool fg_HasYamlKeyStringMetadata(tf_CObjectEntry const &_Entry)
	{
		return bool(_Entry.f_KeyYaml().f_MetadataSlots().m_pStringMetadata);
	}

	template <typename t_CJson>
	struct TCYamlGenerationAnchor
	{
		t_CJson m_Value;
		NStr::CStr m_KeyText;
		umint m_nDefinitions = 0;
		umint m_nDepth = 0;           // Maximum collection depth within the anchored value
		bool m_bWritten = false;
		bool m_bKey = false;
		bool m_bValueUnknown = false; // Only key aliases are safe when the tag and plain text may resolve to a different value.
	};

	template <typename t_CJson>
	struct TCYamlGenerationState
	{
		NContainer::TCMap<NStr::CStr, TCYamlGenerationAnchor<t_CJson>> m_Anchors;
		NContainer::TCMap<NStr::CStr, NStr::CStr> const *m_pDocumentTagHandles = nullptr;
		umint m_nIndentWidth = 0; // Spaces per block level
		umint m_nFlowIndent = 0;  // Absolute indentation in spaces for flow continuation lines
		umint m_nDepth = 0;       // Number of enclosing collections
		umint m_nMaxDepth = 0;    // Nesting limit of the corresponding parser
		bool m_bAllowFlowStyle = true;
		EYamlBlockEnd m_BlockEnd = EYamlBlockEnd::mc_Other;
	};

	template <typename tf_CGenerationState>
	inline_always void fg_CheckYamlGenerationDepth(tf_CGenerationState const &_State, umint _nDepth)
	{
		if (_State.m_nDepth + _nDepth > _State.m_nMaxDepth)
			DMibError("Cannot write YAML beyond the collection nesting limit");
	}

	// Keep the returned guard alive until the collection is complete.
	template <typename tf_CGenerationState>
	inline_always auto fg_EnterYamlCollectionGeneration(tf_CGenerationState *o_pState)
	{
		if (o_pState)
		{
			fg_CheckYamlGenerationDepth(*o_pState, 1);
			++o_pState->m_nDepth;
		}

		return g_OnScopeExit / [o_pState]
			{
				if (o_pState)
					--o_pState->m_nDepth;
			}
		;
	}

	template <typename tf_CStr, typename tf_CGenerationState>
	void fg_AddYamlFlowIndent(tf_CStr &o_String, tf_CGenerationState const *_pState)
	{
		if (!_pState)
			return;

		for (umint iSpace = 0; iSpace < _pState->m_nFlowIndent; ++iSpace)
			o_String += ' ';
	}

	template <typename tf_CJson>
	void fg_AddYamlGenerationAnchor(TCYamlGenerationState<tf_CJson> &o_State, NStr::CStr const &_Name, tf_CJson const &_Value, umint _nDepth)
	{
		auto &Anchor = o_State.m_Anchors[_Name];
		Anchor.m_Value = _Value;
		Anchor.m_nDepth = _nDepth;
		++Anchor.m_nDefinitions;
	}

	// An alias to a tagged key can use its spelling as a key and its resolved type as a value.
	template <typename tf_CJson, typename tf_CObjectEntry>
	inline_never void fg_AddYamlGenerationKeyAnchor(TCYamlGenerationState<tf_CJson> &o_State, tf_CObjectEntry const &_Entry)
	{
		auto KeyYaml = _Entry.f_KeyYaml();
		auto const &Name = _Entry.f_Name();
		auto const &Tag = KeyYaml.f_TagResolved();

		auto &Anchor = o_State.m_Anchors[KeyYaml.f_Anchor()];
		Anchor.m_bKey = true;
		Anchor.m_KeyText = Name;
		Anchor.m_Value = Name;
		++Anchor.m_nDefinitions;

		if (Tag.f_IsEmpty() || Tag == NStr::gc_Str<"!">.m_Str || fg_IsYamlCoreSchemaTag(Tag))
			return;

		Anchor.m_bValueUnknown = KeyYaml.f_ScalarStyle() == EYamlScalarStyle_Plain && fg_GetYamlPlainKind(Name.f_GetStr(), Name.f_GetLen()) != EYamlPlainKind::mc_String;
		fg_SetYamlUserType(Anchor.m_Value, Tag);
	}

	template <typename tf_CJson>
	umint fg_PrepassYamlGenerationChildren(TCYamlGenerationState<tf_CJson> &o_State, tf_CJson const &_Value);

	// Register anchors before emission and return the maximum collection depth relative to this node.
	template <typename tf_CJson>
	inline_always umint fg_PrepassYamlGenerationValue(TCYamlGenerationState<tf_CJson> &o_State, tf_CJson const &_Value)
	{
		auto Type = _Value.f_Type();
		bool bScalar = Type == EJsonType_String || Type == EJsonType_Integer || Type == EJsonType_Float || Type == EJsonType_Boolean || Type == EJsonType_Null;
		umint nDepth = bScalar ? 0 : fg_PrepassYamlGenerationChildren(o_State, _Value);

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (_Value.f_Yaml().f_HasAnchor())
				fg_AddYamlGenerationAnchor(o_State, _Value.f_Yaml().f_Anchor(), _Value, nDepth);
		}

		return nDepth;
	}

	template <typename tf_CJson>
	umint fg_PrepassYamlGenerationChildren(TCYamlGenerationState<tf_CJson> &o_State, tf_CJson const &_Value)
	{
		if constexpr
		(
			requires
			{
				_Value.f_EType();
				_Value.f_UserType();
			}
		)
		{
			if (_Value.f_IsUserType())
				return fg_PrepassYamlGenerationValue(o_State, fg_GetYamlPayload(_Value.f_UserType()));
		}

		umint nChildDepth = 0;
		if (_Value.f_IsObject())
		{
			for (auto &Child : _Value.f_Object())
			{
				if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
				{
					if (Child.f_KeyYaml().f_HasAnchor())
						fg_AddYamlGenerationKeyAnchor(o_State, Child);
				}

				nChildDepth = fg_Max(nChildDepth, fg_PrepassYamlGenerationValue(o_State, Child.f_Value()));
			}
		}
		else if (_Value.f_IsArray())
		{
			for (auto &Child : _Value.f_Array())
				nChildDepth = fg_Max(nChildDepth, fg_PrepassYamlGenerationValue(o_State, Child));
		}
		else
			return 0;

		return nChildDepth + 1;
	}

	template <typename tf_CJson>
	TCYamlGenerationAnchor<tf_CJson> const *fg_FindWrittenYamlAnchor(TCYamlGenerationState<tf_CJson> const &_State, NStr::CStr const &_Alias)
	{
		auto const *pAnchor = _State.m_Anchors.f_FindEqual(_Alias);

		// An alias binds to the most recent definition. After reordering, a repeated name alone cannot identify the intended anchor.
		if (!pAnchor || !pAnchor->m_bWritten || pAnchor->m_nDefinitions != 1)
			return nullptr;

		return pAnchor;
	}

	template <typename tf_CJson>
	bool fg_ShouldEmitYamlAlias(TCYamlGenerationState<tf_CJson> const *_pState, tf_CJson const &_Value, NStr::CStr const &_Alias)
	{
		if (!_pState)
			return !_Alias.f_IsEmpty();

		auto const *pAnchor = fg_FindWrittenYamlAnchor(*_pState, _Alias);

		return pAnchor && !pAnchor->m_bValueUnknown && _Value == pAnchor->m_Value;
	}

	template <typename tf_CJson>
	bool fg_ShouldEmitYamlKeyAlias(TCYamlGenerationState<tf_CJson> const *_pState, NStr::CStr const &_Value, NStr::CStr const &_Alias)
	{
		if (!_pState)
			return !_Alias.f_IsEmpty();

		auto const *pAnchor = fg_FindWrittenYamlAnchor(*_pState, _Alias);
		if (!pAnchor)
			return false;

		if (pAnchor->m_bKey)
			return _Value == pAnchor->m_KeyText;

		return pAnchor->m_Value.f_IsString() && _Value == pAnchor->m_Value.f_String();
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	auto fg_GenerateYamlNode(tf_CStr &o_String, tf_CJson const &_Value, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState, EYamlFlowComments _Comments = EYamlFlowComments::mc_All)
		-> void
	;

	inline void fg_CheckYamlAnchorName(NStr::CStr const &_Name)
	{
		bool bValid = fg_IsYamlPrintable(_Name);
		for (auto pName = _Name.f_GetStr(); *pName; ++pName)
			bValid = bValid && fg_IsYamlAnchorChar(uch8(*pName));

		if (!bValid)
			DMibError("Invalid character in YAML anchor name");
	}

	template <typename tf_CStr, typename tf_CYamlMetadata, typename tf_CGenerationState>
	void fg_GenerateYamlMetadataPrefix(tf_CStr &o_String, tf_CYamlMetadata const &_Yaml, tf_CGenerationState *o_pState, bool _bEmitTag, bool _bTrailingSpace = true)
	{
		bool bEmitTag = _bEmitTag && (!_Yaml.f_TagHandle().f_IsEmpty() || !_Yaml.f_TagResolved().f_IsEmpty());
		if (bEmitTag)
		{
			bool bUseHandle = !_Yaml.f_TagHandle().f_IsEmpty();
			if (bUseHandle)
			{
				NStr::CStr Prefix;
				if (o_pState && o_pState->m_pDocumentTagHandles)
				{
					if (auto *pPrefix = o_pState->m_pDocumentTagHandles->f_FindEqual(_Yaml.f_TagHandle()))
						Prefix = *pPrefix;
				}

				if (Prefix.f_IsEmpty())
				{
					if (_Yaml.f_TagHandle() == NStr::gc_Str<"!">.m_Str)
						Prefix = NStr::gc_Str<"!">.m_Str;
					else if (_Yaml.f_TagHandle() == NStr::gc_Str<"!!">.m_Str)
						Prefix = NStr::gc_Str<"tag:yaml.org,2002:">.m_Str;
				}

				bUseHandle = !Prefix.f_IsEmpty();
				if (bUseHandle && !_Yaml.f_TagResolved().f_IsEmpty())
				{
					auto const &TagSuffix = _Yaml.f_TagSuffix();
					auto const &TagResolved = _Yaml.f_TagResolved();
					bUseHandle
						= !TagSuffix.f_IsEmpty()
						&& Prefix.f_GetLen() + TagSuffix.f_GetLen() == TagResolved.f_GetLen()
						&& TagResolved.f_StartsWith(Prefix)
						&& TagResolved.f_EndsWith(TagSuffix)
					;
				}
			}

			{
				auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

				if (_Yaml.f_TagResolved() == NStr::gc_Str<"!">.m_Str)
					o_String += '!';
				else if (bUseHandle && !(_Yaml.f_TagHandle() == NStr::gc_Str<"!">.m_Str && _Yaml.f_TagSuffix() == _Yaml.f_TagResolved()))
				{
					o_String += _Yaml.f_TagHandle();
					fg_GenerateYamlTagText(o_String, _Yaml.f_TagSuffix(), false);
				}
				else
				{
					o_String += "!<";
					fg_GenerateYamlTagText(o_String, _Yaml.f_TagResolved(), true);
					o_String += ">";
				}
			}
		}

		if (_Yaml.f_HasAnchor())
		{
			if (o_pState)
			{
				if (auto pAnchor = o_pState->m_Anchors.f_FindEqual(_Yaml.f_Anchor()))
					pAnchor->m_bWritten = true;
			}

			fg_CheckYamlAnchorName(_Yaml.f_Anchor());

			if (bEmitTag)
				o_String += ' ';

			auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

			o_String += '&';
			o_String += _Yaml.f_Anchor();
		}

		if (_bTrailingSpace && (bEmitTag || _Yaml.f_HasAnchor()))
			o_String += ' ';
	}

	template <typename tf_CGenerationState>
	bool fg_CanGenerateYamlCoreTags(tf_CGenerationState *o_pState)
	{
		if (!o_pState || !o_pState->m_pDocumentTagHandles)
			return true;

		auto *pCoreHandle = o_pState->m_pDocumentTagHandles->f_FindEqual(NStr::gc_Str<"!!">.m_Str);
		return !pCoreHandle || *pCoreHandle == NStr::gc_Str<"tag:yaml.org,2002:">.m_Str;
	}

	template <typename tf_CGenerationState>
	bool fg_CanGenerateYamlPrimaryTags(tf_CGenerationState *o_pState)
	{
		if (!o_pState || !o_pState->m_pDocumentTagHandles)
			return true;

		auto *pPrimaryHandle = o_pState->m_pDocumentTagHandles->f_FindEqual(NStr::gc_Str<"!">.m_Str);
		return !pPrimaryHandle || *pPrimaryHandle == NStr::gc_Str<"!">.m_Str;
	}

	// Use ! or !! only when the document preserves its default meaning. Otherwise write the resolved tag verbatim.
	template <typename tf_CStr, typename tf_CGenerationState>
	void fg_GenerateYamlTag(tf_CStr &o_String, NStr::CStr const &_Tag, tf_CGenerationState *o_pState)
	{
		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

		auto fGenerateShorthand = [&](NStr::CStr const &_Handle, NStr::CStr const &_Prefix) -> bool
			{
				if (!_Tag.f_StartsWith(_Prefix) || _Tag.f_GetLen() == _Prefix.f_GetLen())
					return false;

				o_String += _Handle;
				fg_GenerateYamlTagText(o_String, _Tag.f_Extract(_Prefix.f_GetLen()), false);

				return true;
			}
		;

		if (fg_CanGenerateYamlPrimaryTags(o_pState) && fGenerateShorthand(NStr::gc_Str<"!">.m_Str, NStr::gc_Str<"!">.m_Str))
			return;

		if (fg_CanGenerateYamlCoreTags(o_pState) && fGenerateShorthand(NStr::gc_Str<"!!">.m_Str, NStr::gc_Str<"tag:yaml.org,2002:">.m_Str))
			return;

		o_String += "!<";
		fg_GenerateYamlTagText(o_String, _Tag, true);
		o_String += '>';
	}

	// Match fg_GetYamlUserTypeName by adding ! only to names without a colon.
	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlUserTypeTag(tf_CStr &o_String, tf_CJson const &_Value, tf_CGenerationState *o_pState)
	{
		auto const &Type = _Value.f_UserType().m_Type;
		if (Type.f_IsEmpty())
			DMibError("YAML requires a nonempty user type name");

		if (fg_IsYamlCoreSchemaTag(Type))
			DMibError("The user type name matches a built-in tag in Malterlib's YAML parser");

		fg_GenerateYamlTag(o_String, Type.f_FindChar(':') < 0 ? NStr::gc_Str<"!">.m_Str + Type : Type, o_pState);
	}

	template <typename tf_CJson>
	bool fg_ShouldEmitYamlTag(tf_CJson const &_Value);

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlUserTypeProperties(tf_CStr &o_String, tf_CJson const &_Value, tf_CGenerationState *o_pState)
	{
		if (_Value.f_Yaml().f_HasTag() && fg_ShouldEmitYamlTag(_Value))
		{
			fg_GenerateYamlMetadataPrefix(o_String, _Value.f_Yaml(), o_pState, true, false);

			return;
		}

		fg_GenerateYamlUserTypeTag(o_String, _Value, o_pState);

		if (_Value.f_Yaml().f_HasAnchor())
		{
			o_String += ' ';
			fg_GenerateYamlMetadataPrefix(o_String, _Value.f_Yaml(), o_pState, false, false);
		}
	}

	template <typename tf_CJson>
	bool fg_ShouldEmitYamlTag(tf_CJson const &_Value)
	{
		if constexpr (!tf_CJson::mc_bPreserveYamlMetadata)
			return true;
		else
		{
			// Undefined values supply their own tag when written.
			if (!_Value.f_IsValid())
				return false;

			auto const &Tag = _Value.f_Yaml().f_TagResolved();
			if (Tag.f_IsEmpty())
				return false;

			if (Tag == NStr::gc_Str<"!">.m_Str)
				return _Value.f_IsString() || _Value.f_IsObject() || _Value.f_IsArray();

			if (Tag == "tag:yaml.org,2002:str")
				return _Value.f_IsString();

			if (Tag == "tag:yaml.org,2002:int")
				return _Value.f_IsInteger();

			if (Tag == "tag:yaml.org,2002:float")
				return _Value.f_IsFloat();

			if (Tag == "tag:yaml.org,2002:bool")
				return _Value.f_IsBoolean();

			if (Tag == "tag:yaml.org,2002:null")
				return _Value.f_IsNull();

			if (Tag == "tag:yaml.org,2002:seq")
				return _Value.f_IsArray();

			if (Tag == "tag:yaml.org,2002:map")
				return _Value.f_IsObject();

			if constexpr
			(
				requires (tf_CJson const &_Json)
				{
					_Json.f_EType();
					_Json.f_UserType();
					_Json.f_Binary();
					_Json.f_Date();
				}
			)
			{
				if (Tag == "tag:yaml.org,2002:binary")
					return _Value.f_EType() == EEJsonType_Binary;

				if (Tag == "tag:yaml.org,2002:timestamp")
					return _Value.f_EType() == EEJsonType_Date && _Value.f_Date().f_IsValid();

				return _Value.f_EType() == EEJsonType_UserType && _Value.f_UserType().m_Type == fg_GetYamlUserTypeName(Tag);
			}

			// Plain JSON represents !!binary and !!timestamp as strings.
			return _Value.f_IsString() || !fg_IsYamlCoreSchemaTag(Tag);
		}
	}

	inline bool fg_ShouldEmitYamlKeyTag(NStr::CStr const &_Tag)
	{
		return !_Tag.f_IsEmpty() && (_Tag == "tag:yaml.org,2002:str" || !fg_IsYamlCoreSchemaTag(_Tag));
	}

	template <typename tf_CJson>
	bool fg_HasYamlProperties(tf_CJson const &_Value)
	{
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			return _Value.f_Yaml().f_HasAnchor() || (_Value.f_Yaml().f_HasTag() && fg_ShouldEmitYamlTag(_Value));
		else
			return false;
	}

	template <typename tf_CStr, typename tf_CGenerationState>
	void fg_GenerateYamlCoreTag(tf_CStr &o_String, ch8 const *_pName, tf_CGenerationState *o_pState)
	{
		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

		bool bShorthand = fg_CanGenerateYamlCoreTags(o_pState);
		o_String += bShorthand ? "!!" : "!<tag:yaml.org,2002:";
		o_String += _pName;
		if (!bShorthand)
			o_String += '>';
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlArray(tf_CStr &o_String, tf_CJson const &_Value, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		auto DepthScope = fg_EnterYamlCollectionGeneration(o_pState);

		o_String += '[';

		bool bFirst = true;
		for (auto const &Child : _Value)
		{
			if (!bFirst)
				o_String += ", ";
			else if constexpr
			(
				requires
				{
					Child.f_Yaml().f_LeadingComment();
				}
			)
			{
				if (!Child.f_Yaml().f_LeadingComment().f_IsEmpty())
					o_String += ' ';
			}

			fg_GenerateYamlNode(o_String, Child, _Flags, o_pState);
			bFirst = false;
		}

		o_String += ']';
	}

	template <typename tf_CStr>
	void fg_GenerateYamlBlockComment(tf_CStr &o_String, NStr::CStr const &_Comment, umint _Depth, ch8 const *_pPrettySeparator);

	template <typename tf_CStr>
	void fg_AddYamlPrintableText(tf_CStr &o_String, uch8 const *_pText, uch8 const *_pEnd)
	{
		auto pText = _pText;
		while (true)
		{
			auto pFound = fg_FindYamlUnprintable(pText, _pEnd);
			o_String.f_AddString(reinterpret_cast<ch8 const *>(pText), pFound - pText);
			if (pFound == _pEnd)
				return;

			o_String += "\xef\xbf\xbd";

			umint nBytes = 0;
			fg_GetYamlUnprintable(reinterpret_cast<ch8 const *>(pFound), nBytes);
			pText = pFound + nBytes;
		}
	}

	// Comments supplied by callers may lack a leading # on some lines. YAML comments have no escapes, so replace unprintable text with U+FFFD.
	template <typename tf_CStr>
	inline_never void fg_AddYamlCommentText(tf_CStr &o_String, ch8 const *_pText, umint _nLen)
	{
		auto pText = reinterpret_cast<uch8 const *>(_pText);
		auto pEnd = pText + _nLen;
		while (true)
		{
			auto pLineEnd = pText;
			while (pLineEnd != pEnd && *pLineEnd != '\r' && *pLineEnd != '\n')
				++pLineEnd;

			auto pContent = pText;
			while (pContent != pLineEnd && (*pContent == ' ' || *pContent == '\t'))
				++pContent;

			if (pContent != pLineEnd && *pContent != '#')
			{
				o_String.f_AddString(reinterpret_cast<ch8 const *>(pText), pContent - pText);
				o_String += "# ";
				pText = pContent;
			}

			fg_AddYamlPrintableText(o_String, pText, pLineEnd);
			if (pLineEnd == pEnd)
				return;

			o_String += ch8(*pLineEnd);
			pText = pLineEnd + 1;
		}
	}

	inline_never inline NStr::CStr fg_GetYamlCommentOnOneLine(NStr::CStr const &_Comment)
	{
		auto pStart = reinterpret_cast<uch8 const *>(_Comment.f_GetStr());
		auto pEnd = pStart + _Comment.f_GetLen();
		fg_TrimYamlStringRange(pStart, pEnd);

		NStr::CStr Comment;
		{
			NStr::CStr::CAppender Appender(Comment);
			for (auto pText = pStart; pText != pEnd; ++pText)
			{
				if (*pText == '\r' && pText[1] == '\n')
					continue;

				Appender += *pText == '\r' || *pText == '\n' ? uch8(' ') : *pText;
			}
		}

		return Comment;
	}

	template <typename tf_CStr, typename tf_CYamlView>
	void fg_GenerateYamlLineComment(tf_CStr &o_String, tf_CYamlView const &_Yaml)
	{
		auto const &LineComment = _Yaml.f_LineComment();
		auto pStart = LineComment.f_GetStr();
		auto pEnd = pStart + LineComment.f_GetLen();
		bool bBlank = true;
		bool bLineBreak = false;
		for (auto pText = pStart; pText != pEnd; ++pText)
		{
			bBlank = bBlank && fg_IsYamlTrimChar(uch8(*pText));
			bLineBreak = bLineBreak || *pText == '\r' || *pText == '\n';
		}

		if (bBlank)
			return;

		if (bLineBreak || (*pStart != ' ' && *pStart != '\t'))
			o_String += ' ';

		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Comment);

		// A second comment line could become the first line of a block scalar.
		if (bLineBreak)
		{
			auto OneLine = fg_GetYamlCommentOnOneLine(LineComment);
			fg_AddYamlCommentText(o_String, OneLine.f_GetStr(), OneLine.f_GetLen());
		}
		else
			fg_AddYamlCommentText(o_String, pStart, pEnd - pStart);
	}

	// Bound the length of the emitted key, including quotes, properties and possible escapes. Overestimating only adds an explicit key indicator.
	template <typename tf_CKeyYaml, typename tf_CObjectEntry>
	inline_never bool fg_IsYamlLongKey(tf_CObjectEntry const &_Entry, tf_CKeyYaml const &_KeyYaml)
	{
		umint nCharacters = 2;
		if constexpr (!NTraits::cIsSame<tf_CKeyYaml, CEmpty>)
		{
			umint nTagCharacters = fg_Max(_KeyYaml.f_TagHandle().f_GetLen() + _KeyYaml.f_TagSuffix().f_GetLen() * 3, _KeyYaml.f_TagResolved().f_GetLen() * 3);
			nCharacters += _KeyYaml.f_Anchor().f_GetLen() + nTagCharacters + 8;
		}

		for (auto pName = _Entry.f_Name().f_GetStr(); *pName; ++pName)
		{
			auto Character = uch8(*pName);
			bool bEscapedASCII = Character < 0x80 && (gc_YamlDoubleQuotedStops.m_rContains[Character] || Character == '\'');
			if (bEscapedASCII || Character == 0xc2 || Character == 0xef)
				nCharacters += 6;
			else if ((Character & 0xc0) != 0x80)
				++nCharacters;
		}

		return nCharacters > gc_YamlImplicitKeyMaxLen;
	}

	// Even six characters per escaped byte leave a 128-byte name without properties below the implicit key limit.
	template <typename tf_CJson, typename tf_CObjectEntry, typename tf_CGenerationState>
	inline_always bool fg_YamlKeyNeedsIndicator(tf_CObjectEntry const &_Entry, tf_CGenerationState const *_pState)
	{
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (!fg_HasYamlKeyStringMetadata(_Entry))
				return _Entry.f_Name().f_GetLen() > 128 && fg_IsYamlLongKey(_Entry, CEmpty());

			auto KeyYaml = _Entry.f_KeyYaml();
			if (!KeyYaml.f_Alias().f_IsEmpty() && fg_ShouldEmitYamlKeyAlias(_pState, _Entry.f_Name(), KeyYaml.f_Alias()))
				return KeyYaml.f_Alias().f_GetLen() + 2 > gc_YamlImplicitKeyMaxLen; // Include '*' and the space before ':'.

			return (KeyYaml.f_HasTag() || KeyYaml.f_HasAnchor() || _Entry.f_Name().f_GetLen() > 128) && fg_IsYamlLongKey(_Entry, KeyYaml);
		}
		else
			return _Entry.f_Name().f_GetLen() > 128 && fg_IsYamlLongKey(_Entry, CEmpty());
	}

	// Return true for an alias so the caller separates it from the colon, which would otherwise extend the alias name.
	template <typename tf_CJson, typename tf_CStr, typename tf_CObjectEntry, typename tf_CGenerationState>
	bool fg_GenerateYamlKey(tf_CStr &o_String, tf_CObjectEntry const &_Entry, tf_CGenerationState *o_pState)
	{
		auto const &Name = _Entry.f_Name();
		auto Style = EYamlScalarStyle_Unspecified;
		bool bPlain = false;

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			auto KeyYaml = _Entry.f_KeyYaml();
			Style = KeyYaml.f_ScalarStyle();

			if (fg_HasYamlKeyStringMetadata(_Entry))
			{
				if (!KeyYaml.f_Alias().f_IsEmpty() && fg_ShouldEmitYamlKeyAlias(o_pState, Name, KeyYaml.f_Alias()))
				{
					auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

					o_String += '*';
					o_String += KeyYaml.f_Alias();

					return true;
				}

				bool bEmitTag = fg_ShouldEmitYamlKeyTag(KeyYaml.f_TagResolved());
				fg_GenerateYamlMetadataPrefix(o_String, KeyYaml, o_pState, bEmitTag);

				// An emitted key tag suppresses implicit conversion of the key text.
				bPlain = Style == EYamlScalarStyle_Plain && bEmitTag && fg_IsYamlPlainSyntaxSafe(Name);
			}
		}

		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Key);

		if (Style == EYamlScalarStyle_SingleQuoted && fg_IsYamlSingleQuotedSafe(Name))
			fg_GenerateYamlSingleQuotedString(o_String, Name);
		else if (Style != EYamlScalarStyle_DoubleQuoted && (bPlain || fg_IsYamlPlainSafe(Name)))
			o_String += Name;
		else
			fg_GenerateYamlQuotedString(o_String, Name);

		return false;
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlObject(tf_CStr &o_String, tf_CJson const &_Value, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		auto DepthScope = fg_EnterYamlCollectionGeneration(o_pState);

		o_String += '{';

		bool bFirst = true;
		for (auto const &Child : _Value)
		{
			if (!bFirst)
				o_String += ", ";

			auto Comments = EYamlFlowComments::mc_All;
			if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			{
				auto const &KeyComment = Child.f_KeyYaml().f_LeadingComment();
				auto const &KeyLineComment = Child.f_KeyYaml().f_LineComment();
				if (!KeyComment.f_IsEmpty() || !KeyLineComment.f_IsEmpty())
				{
					o_String += '\n';

					if (!KeyComment.f_IsEmpty())
						fg_GenerateYamlBlockComment(o_String, KeyComment, 0, "  ");

					if (!KeyLineComment.f_IsEmpty())
						fg_GenerateYamlBlockComment(o_String, KeyLineComment, 0, "  ");

					fg_AddYamlFlowIndent(o_String, o_pState);

					// A key and its value can share one leading comment.
					if (Child.f_Value().f_Yaml().f_LeadingComment() == KeyComment)
						Comments = EYamlFlowComments::mc_AllButLeading;
				}
			}

			if (fg_YamlKeyNeedsIndicator<tf_CJson>(Child, o_pState))
				o_String += "? ";

			if (fg_GenerateYamlKey<tf_CJson>(o_String, Child, o_pState))
				o_String += ' ';

			o_String += ": ";
			fg_GenerateYamlNode(o_String, Child.f_Value(), _Flags, o_pState, Comments);
			bFirst = false;
		}

		o_String += '}';
	}

	template <typename tf_CText>
	void fg_AddYamlFiniteFloat(tf_CText &o_Text, fp64 _Value, EJsonDialectFlag _Flags)
	{
		using CFormatType = typename NStr::TCStringFormatterAll<typename tf_CText::CFormat, fp64>::CFormatType;
		typename CFormatType::COptionsFloat Options;
		if (_Flags & EJsonDialectFlag_HighPrecisionFloat)
		{
			Options.m_FloatFormat = CFormatType::COptionsFloat::EFloatFormat_ShortestLowerCase;
			Options.m_MinDigits = CFormatType::COptionsFloat::mc_MinDigitsRoundTrip;
		}

		aint nCharacters = o_Text.f_GetLen();
		CFormatType::fs_AddToStrStatic(o_Text, nCharacters, typename CFormatType::CType(_Value), Options);
		o_Text.f_SetStrLen(nCharacters);
	}

	// Fixed-point output may need more than 300 leading fractional zeros. Keep the buffer off the stack of callers formatting other types.
	inline_never inline NStr::CFStr512 fg_FormatYamlFloat(fp64 _Value, EJsonDialectFlag _Flags)
	{
		if (_Value.f_IsInfinity())
			return _Value.f_GetSign() < 0 ? "-.inf" : ".inf";

		if (_Value.f_IsNan())
			return ".nan";

		NStr::CFStr512 Text;
		fg_AddYamlFiniteFloat(Text, _Value, _Flags);

		return Text;
	}

	// The returned integer text borrows o_Buffer. Unsupported scalar types return an empty view.
	template <typename tf_CJson>
	NStr::CStrPtr fg_FormatYamlScalar(ch8 (&o_Buffer)[gc_YamlIntegerMaxLen], tf_CJson const &_Value)
	{
		auto fText = [](ch8 const *_pText, umint _nCharacters) -> NStr::CStrPtr
			{
				NStr::CStrPtr Text;
				Text.f_SetConstPtr(_pText, _nCharacters);

				return Text;
			}
		;

		switch (_Value.f_Type())
		{
		case EJsonType_Null: return fText("null", 4);
		case EJsonType_Boolean: return _Value.f_Boolean() ? fText("true", 4) : fText("false", 5);
		case EJsonType_Integer:
			{
				int64 Value = _Value.f_Integer();
				uint64 Magnitude = Value < 0 ? uint64(0) - uint64(Value) : uint64(Value);

				auto pEnd = o_Buffer + gc_YamlIntegerMaxLen;
				auto pWrite = pEnd;

				// Extract two digits per division to shorten the chain of dependent divisions.
				while (Magnitude >= 10)
				{
					uint32 Digits = uint32(Magnitude % 100);
					Magnitude /= 100;
					*--pWrite = ch8('0' + Digits % 10);
					*--pWrite = ch8('0' + Digits / 10);
				}

				if (Magnitude || pWrite == pEnd)
					*--pWrite = ch8('0' + Magnitude);

				if (Value < 0)
					*--pWrite = '-';

				return fText(pWrite, pEnd - pWrite);
			}
		default: return {};
		}
	}

	template <typename tf_CStr>
	void fg_GenerateYamlScalarText(tf_CStr &o_String, NStr::CStr const &_Text, EYamlScalarStyle _Style, bool _bPlain)
	{
		if (_Style == EYamlScalarStyle_SingleQuoted && fg_IsYamlSingleQuotedSafe(_Text))
			fg_GenerateYamlSingleQuotedString(o_String, _Text);
		else if (!_bPlain || _Style == EYamlScalarStyle_DoubleQuoted)
			fg_GenerateYamlQuotedString(o_String, _Text);
		else
			o_String += _Text;
	}

	template <typename tf_CStr>
	inline_never void fg_GenerateYamlFloat(tf_CStr &o_String, fp64 _Value, EJsonDialectFlag _Flags, EYamlScalarStyle _Style, bool _bEmittedTag)
	{
		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Number);

		if constexpr
		(
			requires
			{
				o_String.f_Commit();
			}
		)
		{
			if (!_bEmittedTag && !_Value.f_IsInvalid())
			{
				auto Committed = o_String.f_Commit();
				fg_AddYamlFiniteFloat(Committed.m_String, _Value, _Flags);

				return;
			}
		}

		auto Text = fg_FormatYamlFloat(_Value, _Flags);
		if (_bEmittedTag)
			fg_GenerateYamlScalarText(o_String, NStr::CStr(Text), _Style, true);
		else
			o_String.f_AddString(Text.f_GetStr(), Text.f_GetLen());
	}

	template <typename tf_CStr, typename tf_CJson>
	void fg_GenerateYamlString(tf_CStr &o_String, tf_CJson const &_Value, bool _bEmittedTag)
	{
		auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_String);

		auto const &Text = _Value.f_String();
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			auto Style = _Value.f_Yaml().f_ScalarStyle();
			bool bPlain = false;
			if (Style == EYamlScalarStyle_Plain)
			{
				// A bare ! or !!str prevents implicit conversion even when the plain text looks numeric.
				auto const &Tag = _Value.f_Yaml().f_TagResolved();
				bPlain = _bEmittedTag && (Tag == "!" || Tag == "tag:yaml.org,2002:str") ? fg_IsYamlPlainSyntaxSafe(Text) : fg_IsYamlPlainSafe(Text);
			}

			fg_GenerateYamlScalarText(o_String, Text, Style, bPlain);
		}
		else
			fg_GenerateYamlScalarText(o_String, Text, EYamlScalarStyle_Plain, fg_IsYamlPlainSafe(Text));
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlNode(tf_CStr &o_String, tf_CJson const &_Value, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState, EYamlFlowComments _Comments)
	{
		bool bEmittedTag = false;
		bool bHasStringMetadata = false;
		auto Style = EYamlScalarStyle_Unspecified;
		auto Type = _Value.f_Type();

		// A tag alone can represent a null payload. Keep explicit null text where an empty node would mean undefined.
		bool bNull = Type == EJsonType_Null;
		if constexpr
		(
			requires
			{
				_Value.f_UserType();
			}
		)
		{
			bNull = bNull || (_Value.f_IsUserType() && _Value.f_UserType().m_Value.f_IsNull());
		}

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			Style = _Value.f_Yaml().f_ScalarStyle();
			bHasStringMetadata = fg_HasYamlStringMetadata(_Value);
			if (bHasStringMetadata)
			{
				auto const &Yaml = _Value.f_Yaml();
				if (_Comments == EYamlFlowComments::mc_All && !Yaml.f_LeadingComment().f_IsEmpty())
				{
					auto const &LeadingComment = Yaml.f_LeadingComment();
					{
						auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Comment);

						auto Text = fg_TrimYamlCommentStart(LeadingComment);
						fg_AddYamlCommentText(o_String, Text.f_GetStr(), Text.f_GetLen());
					}

					if (!LeadingComment.f_EndsWith("\n") && !LeadingComment.f_EndsWith("\r"))
						o_String += '\n';

					fg_AddYamlFlowIndent(o_String, o_pState);
				}

				if (!Yaml.f_Alias().f_IsEmpty())
				{
					if (fg_ShouldEmitYamlAlias(o_pState, _Value, Yaml.f_Alias()))
					{
						// The parser counts the full depth of the expanded alias at this position.
						if (o_pState)
							fg_CheckYamlGenerationDepth(*o_pState, o_pState->m_Anchors.f_FindEqual(Yaml.f_Alias())->m_nDepth);

						{
							auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Metadata);

							o_String += '*';
							o_String += Yaml.f_Alias();
						}
						goto l_EmitComments;
					}
				}
				else if (fg_HasYamlProperties(_Value))
				{
					bEmittedTag = Yaml.f_HasTag() && fg_ShouldEmitYamlTag(_Value);

					// Quoting a number or boolean without a matching core tag would turn it into a string.
					if (bEmittedTag && !fg_IsYamlCoreSchemaTag(Yaml.f_TagResolved()))
						Style = EYamlScalarStyle_Plain;

					bNull = bNull && bEmittedTag && Yaml.f_TagResolved() != "tag:yaml.org,2002:null" && Yaml.f_TagResolved() != gc_YamlUndefinedTag.m_Str;
					fg_GenerateYamlMetadataPrefix(o_String, Yaml, o_pState, bEmittedTag, !bNull);
					if (bNull)
						goto l_EmitComments;
				}
			}
		}

		switch (Type)
		{
		case EJsonType_String: fg_GenerateYamlString(o_String, _Value, bEmittedTag); break;
		case EJsonType_Float: fg_GenerateYamlFloat(o_String, _Value.f_Float(), _Flags, Style, bEmittedTag); break;
		case EJsonType_Null:
		case EJsonType_Integer:
		case EJsonType_Boolean:
			{
				ch8 Buffer[gc_YamlIntegerMaxLen];
				auto Text = fg_FormatYamlScalar(Buffer, _Value);
				auto ColorScope = fg_YamlColorScope(o_String, Type == EJsonType_Integer ? EYamlColorToken_Number : EYamlColorToken_Constant);

				if (bEmittedTag)
					fg_GenerateYamlScalarText(o_String, NStr::CStr(Text), Style, true);
				else
					o_String.f_AddString(Text.f_GetStr(), Text.f_GetLen());
			}
			break;
		case EJsonType_Invalid:
			if (!(_Flags & EJsonDialectFlag_AllowUndefined))
				DMibError("Set EJsonDialectFlag_AllowUndefined to write undefined YAML values");

			fg_GenerateYamlTag(o_String, gc_YamlUndefinedTag.m_Str, o_pState);

			break;
		case EJsonType_Object: fg_GenerateYamlObject(o_String, _Value.f_Object(), _Flags, o_pState); break;
		case EJsonType_Array: fg_GenerateYamlArray(o_String, _Value.f_Array(), _Flags, o_pState); break;
		default:
			if constexpr
			(
				requires
				{
					_Value.f_UserType();
				}
			)
			{
				if (_Value.f_IsUserType())
				{
					if (!bEmittedTag)
						fg_GenerateYamlUserTypeTag(o_String, _Value, o_pState);

					auto const &UserType = _Value.f_UserType();
					if (!UserType.m_Value.f_IsValid())
						DMibError("YAML cannot represent an undefined user type payload");

					// Write !undefined null explicitly to distinguish it from the empty !undefined node.
					if (UserType.m_Value.f_IsNull() && UserType.m_Type != "undefined")
						break;

					if (!bEmittedTag)
						o_String += ' ';

					fg_GenerateYamlNode(o_String, fg_GetYamlPayload(_Value.f_UserType()), _Flags, o_pState);
				}
				else if (_Value.f_IsBinary() || _Value.f_IsDate())
				{
					bool bBinary = _Value.f_IsBinary();
					if (!bEmittedTag)
					{
						fg_GenerateYamlCoreTag(o_String, bBinary ? "binary" : "timestamp", o_pState);
						o_String += ' ';
					}

					if (bBinary)
					{
						auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_String);

						auto Text = fg_Base64Encode(_Value.f_Binary());
						fg_GenerateYamlScalarText(o_String, Text, Style, !Text.f_IsEmpty());
					}
					else if (_Value.f_Date().f_IsValid())
					{
						auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Number);

						fg_GenerateYamlScalarText(o_String, NEncoding::fg_FormatYamlTimestamp(_Value.f_Date()), Style, true);
					}
					else
					{
						auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Constant);

						o_String += "null";
					}
				}
				else
					o_String += "null";
			}
			else
				o_String += "null";

			break;
		}

	l_EmitComments:
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			auto const &Yaml = _Value.f_Yaml();
			if (bHasStringMetadata && _Comments != EYamlFlowComments::mc_None && (!Yaml.f_LineComment().f_IsEmpty() || !Yaml.f_TrailingComment().f_IsEmpty()))
			{
				fg_GenerateYamlLineComment(o_String, Yaml);
				o_String += '\n';

				if (!Yaml.f_TrailingComment().f_IsEmpty())
				{
					auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Comment);

					fg_AddYamlCommentText(o_String, Yaml.f_TrailingComment().f_GetStr(), Yaml.f_TrailingComment().f_GetLen());
					if (!Yaml.f_TrailingComment().f_EndsWith("\n") && !Yaml.f_TrailingComment().f_EndsWith("\r"))
						o_String += '\n';
				}

				fg_AddYamlFlowIndent(o_String, o_pState);
			}
		}
	}
}
