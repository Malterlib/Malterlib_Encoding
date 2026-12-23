// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	template <typename tf_CStr>
	void fg_AddYamlBlockIndent(tf_CStr &o_String, umint _Depth, ch8 const *_pPrettySeparator)
	{
		if (_pPrettySeparator[0] == ' ' && _pPrettySeparator[1] == ' ' && _pPrettySeparator[2] == 0)
		{
			static constexpr ch8 c_Spaces[] = "                                ";
			umint nSpaces = _Depth * 2;
			while (nSpaces > 0)
			{
				auto nAdd = fg_Min(nSpaces, sizeof(c_Spaces) - 1);
				o_String.f_AddString(c_Spaces, nAdd);
				nSpaces -= nAdd;
			}
		}
		else
		{
			for (umint iDepth = 0; iDepth < _Depth; ++iDepth)
				o_String += _pPrettySeparator;
		}
	}

	template <typename tf_CStr>
	void fg_AddYamlBlockIndentHint(tf_CStr &o_String, smint _IndentHint)
	{
		DMibFastCheck(_IndentHint <= 9);
		static constexpr ch8 c_Spaces[] = "         ";
		if (_IndentHint > 0)
			o_String.f_AddString(c_Spaces, _IndentHint);
	}

	template <typename tf_CStr>
	void fg_GenerateYamlBlockComment(tf_CStr &o_String, NStr::CStr const &_Comment, umint _Depth, ch8 const *_pPrettySeparator)
	{
		auto pComment = _Comment.f_GetStr();
		auto pEnd = pComment + _Comment.f_GetLen();
		while (pComment != pEnd)
		{
			if (*pComment != ' ' && *pComment != '\t' && *pComment != '\r' && *pComment != '\n')
				fg_AddYamlBlockIndent(o_String, _Depth, _pPrettySeparator);

			auto pCommentLineStart = pComment;
			while (pComment != pEnd && *pComment != '\r' && *pComment != '\n')
				++pComment;

			{
				auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_Comment);

				fg_AddYamlCommentText(o_String, pCommentLineStart, pComment - pCommentLineStart);
			}
			o_String += '\n';

			if (pComment != pEnd)
				NStr::fg_ParseEndOfLine(pComment);
		}
	}

	inline ch8 fg_GetYamlDefaultChompIndicator(NStr::CStr const &_Text)
	{
		if (_Text.f_IsEmpty())
			return '-';

		umint nLineBreaks = 0;

		auto pText = _Text.f_GetStr();
		for (auto iText = _Text.f_GetLen(); iText > 0; --iText)
		{
			if (pText[iText - 1] != '\n' && pText[iText - 1] != '\r')
				break;

			++nLineBreaks;
		}

		if (!nLineBreaks)
			return '-';

		// Clip retains one final line break only if the scalar has content.
		if (nLineBreaks > 1 || nLineBreaks == umint(_Text.f_GetLen()))
			return '+';

		return 0;
	}

	// Block scalars have no escapes, and a literal carriage return would be normalized to a line feed.
	inline bool fg_IsYamlBlockScalarSafe(NStr::CStr const &_Text)
	{
		return _Text.f_FindChar('\r') < 0 && fg_IsYamlPrintable(_Text);
	}

	// An explicit indentation indicator protects leading spaces on the first nonempty line from being stripped as indentation.
	inline bool fg_YamlBlockScalarNeedsIndentHint(NStr::CStr const &_Text)
	{
		auto pFirstLine = _Text.f_GetStr();
		while (*pFirstLine == '\n')
			++pFirstLine;

		return *pFirstLine == ' ';
	}

	// Avoid explicit indentation at the root because parsers disagree on its base. A following comment can also become text if every line is blank.
	inline bool fg_IsYamlRootBlockScalarSafe(NStr::CStr const &_Text)
	{
		auto pFirstLine = _Text.f_GetStr();
		while (*pFirstLine == '\n')
			++pFirstLine;

		return *pFirstLine && *pFirstLine != ' ';
	}

	// Prefer quotes when trailing blank lines could be mistaken for separation after the scalar.
	inline bool fg_YamlTextNeedsBlockScalar(NStr::CStr const &_Text)
	{
		return _Text.f_FindChar('\n') >= 0 && fg_GetYamlDefaultChompIndicator(_Text) != '+' && fg_IsYamlBlockScalarSafe(_Text);
	}

	template <typename tf_CJson>
	bool fg_YamlStringNeedsBlockScalar(tf_CJson const &_Value)
	{
		if (!_Value.f_IsString())
			return false;

		auto const &Text = _Value.f_String();
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (_Value.f_Yaml().f_ScalarStyle() == EYamlScalarStyle_Literal || _Value.f_Yaml().f_ScalarStyle() == EYamlScalarStyle_Folded)
				return !Text.f_IsEmpty() && fg_IsYamlBlockScalarSafe(Text); // A following comment could become the first line of content.
		}

		return fg_YamlTextNeedsBlockScalar(Text);
	}

	// Blank lines before a comment can extend the preceding block scalar.
	template <typename tf_CStr, typename tf_CGenerationState>
	void fg_GenerateYamlEntryComment(tf_CStr &o_String, NStr::CStr const &_Comment, umint _Depth, ch8 const *_pPrettySeparator, tf_CGenerationState *o_pState)
	{
		if (!o_pState || o_pState->m_BlockEnd == EYamlBlockEnd::mc_Other)
		{
			fg_GenerateYamlBlockComment(o_String, _Comment, _Depth, _pPrettySeparator);

			return;
		}

		auto Comment = fg_YamlCommentAtNodeIndent(_Comment);
		if (o_pState->m_BlockEnd == EYamlBlockEnd::mc_Scalar)
			Comment = fg_TrimYamlCommentStart(Comment);

		if (Comment.f_IsEmpty())
			return;

		fg_GenerateYamlBlockComment(o_String, Comment, _Depth, _pPrettySeparator);
		o_pState->m_BlockEnd = EYamlBlockEnd::mc_ScalarComment;
	}

	template <typename tf_CJson>
	bool fg_YamlUserTypeHasBlockPayload(tf_CJson const &_Value)
	{
		if constexpr
		(
			tf_CJson::mc_bPreserveYamlMetadata && requires
			{
				_Value.f_UserType();
			}
		)
		{
			if (!_Value.f_IsUserType())
				return false;

			auto const &Payload = _Value.f_UserType().m_Value;
			bool bHasEntries = Payload.f_IsObject() ? !Payload.f_Object().f_IsEmpty() : Payload.f_IsArray() && !Payload.f_Array().f_IsEmpty();

			return bHasEntries && (_Value.f_Yaml().f_NodeStyle() == EYamlNodeStyle_Block || Payload.f_Yaml().f_NodeStyle() == EYamlNodeStyle_Block);
		}
		else
			return false;
	}

	template <typename tf_CJson>
	inline_always EYamlBlockContent fg_GetYamlBlockContent(tf_CJson const &_Value, bool _bAllowFlowStyle)
	{
		auto Type = _Value.f_Type();
		bool bObject = Type == EJsonType_Object;
		bool bArray = Type == EJsonType_Array;
		bool bCollection = bObject || bArray;
		if (bObject ? _Value.f_Object().f_IsEmpty() : bArray && _Value.f_Array().f_IsEmpty())
			return EYamlBlockContent::mc_Inline;

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			auto const &Yaml = _Value.f_Yaml();
			if (fg_HasYamlStringMetadata(_Value) && !Yaml.f_Alias().f_IsEmpty())
				return EYamlBlockContent::mc_Inline;

			if (bCollection && Yaml.f_NodeStyle() != EYamlNodeStyle_Unspecified)
				return Yaml.f_NodeStyle() == EYamlNodeStyle_Block || !_bAllowFlowStyle ? EYamlBlockContent::mc_Collection : EYamlBlockContent::mc_Inline;

			if (fg_YamlUserTypeHasBlockPayload(_Value))
				return EYamlBlockContent::mc_Collection;

			if (Yaml.f_ScalarStyle() == EYamlScalarStyle_Literal || Yaml.f_ScalarStyle() == EYamlScalarStyle_Folded)
			{
				if (Type == EJsonType_String)
					return fg_YamlStringNeedsBlockScalar(_Value) ? EYamlBlockContent::mc_Scalar : EYamlBlockContent::mc_Inline;

				if constexpr
				(
					requires
					{
						_Value.f_Binary();
					}
				)
				{
					if (_Value.f_IsBinary())
						return _Value.f_Binary().f_IsEmpty() ? EYamlBlockContent::mc_Inline : EYamlBlockContent::mc_Scalar;
				}

				// An untagged block scalar would turn a number, boolean or null into a string.
				bool bCoreTag = Yaml.f_HasTag() && fg_ShouldEmitYamlTag(_Value) && fg_IsYamlCoreSchemaTag(Yaml.f_TagResolved());
				if (bCoreTag && (Type == EJsonType_Null || Type == EJsonType_Integer || Type == EJsonType_Float || Type == EJsonType_Boolean))
					return EYamlBlockContent::mc_Scalar;
			}

			if (!bCollection && fg_HasYamlProperties(_Value))
				return EYamlBlockContent::mc_Inline;
		}

		if (bCollection)
			return EYamlBlockContent::mc_Collection;

		return Type == EJsonType_String && fg_YamlTextNeedsBlockScalar(_Value.f_String()) ? EYamlBlockContent::mc_Scalar : EYamlBlockContent::mc_Inline;
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlBlockCollection(tf_CStr &o_String, tf_CJson const &_Value, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState);

	// Measure explicit indentation from the parent. At the root (_ParentDepth == -1), callers must supply text that needs no indentation indicator.
	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlBlockScalar(tf_CStr &o_String, tf_CJson const &_Value, umint _Depth, smint _ParentDepth, ch8 const *_pPrettySeparator, tf_CGenerationState *o_pState)
	{
		auto const &Text = _Value.f_String();
		auto pLine = Text.f_GetStr();

		bool bFolded = false;
		smint IndentHint = -1;
		uch8 ChompIndicator = fg_GetYamlDefaultChompIndicator(Text);

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			bFolded = _Value.f_Yaml().f_ScalarStyle() == EYamlScalarStyle_Folded;

			// Callers can set metadata independently of the text.
			smint RecordedHint = _Value.f_Yaml().f_BlockIndentHint();
			if (_ParentDepth >= 0 && RecordedHint >= 1 && RecordedHint <= 9)
				IndentHint = RecordedHint;

			// Keep a recorded chomp indicator only if it preserves the current trailing line breaks.
			uch8 RecordedChomp = _Value.f_Yaml().f_ChompIndicator();
			if (Text.f_IsEmpty() ? RecordedChomp == '+' || RecordedChomp == '-' : !ChompIndicator && RecordedChomp == '+')
				ChompIndicator = RecordedChomp;
		}

		if (o_pState)
			o_pState->m_BlockEnd = EYamlBlockEnd::mc_Scalar;

		if (IndentHint < 0 && fg_YamlBlockScalarNeedsIndentHint(Text))
			IndentHint = smint(fg_Clamp(umint(NStr::fg_StrLen(_pPrettySeparator)), umint(1), umint(9)));

		o_String += bFolded ? '>' : '|';

		if (ChompIndicator)
			o_String += ch8(ChompIndicator);

		if (IndentHint >= 0)
			o_String += ch8('0' + IndentHint);

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (!_Value.f_Yaml().f_LineComment().f_IsEmpty())
				fg_GenerateYamlLineComment(o_String, _Value.f_Yaml());
		}

		o_String += '\n';

		while (*pLine)
		{
			if (IndentHint < 0)
				fg_AddYamlBlockIndent(o_String, _Depth + 1, _pPrettySeparator);
			else
			{
				fg_AddYamlBlockIndent(o_String, umint(_ParentDepth), _pPrettySeparator);
				fg_AddYamlBlockIndentHint(o_String, IndentHint);
			}

			auto pLineStart = pLine;
			NStr::fg_ParseToEndOfLine(pLine);

			{
				auto ColorScope = fg_YamlColorScope(o_String, EYamlColorToken_String);

				o_String.f_AddString(pLineStart, pLine - pLineStart);
			}
			o_String += '\n';

			// Folding consumes one break between ordinary lines. Insert a blank line to preserve the original break.
			if (bFolded && pLine != pLineStart && *pLineStart != ' ' && *pLineStart != '\t')
			{
				auto pNextText = pLine;
				while (*pNextText == '\n')
					++pNextText;

				if (*pNextText && *pNextText != ' ' && *pNextText != '\t')
					o_String += '\n';
			}

			NStr::fg_ParseEndOfLine(pLine);
		}
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	auto fg_GenerateYamlBlockScalarNode
		(
			tf_CStr &o_String
			, tf_CJson const &_Value
			, umint _Depth
			, smint _ParentDepth
			, ch8 const *_pPrettySeparator
			, EJsonDialectFlag _Flags
			, tf_CGenerationState *o_pState
		)
		-> void
	{
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			bool bHasTag = _Value.f_Yaml().f_HasTag() && fg_ShouldEmitYamlTag(_Value);

			if constexpr
			(
				requires
				{
					_Value.f_Binary();
				}
			)
			{
				if (_Value.f_IsBinary() && !bHasTag)
				{
					fg_GenerateYamlCoreTag(o_String, "binary", o_pState);
					o_String += ' ';
				}
			}

			fg_GenerateYamlMetadataPrefix(o_String, _Value.f_Yaml(), o_pState, bHasTag);

			if (!_Value.f_IsString())
			{
				ch8 Buffer[gc_YamlIntegerMaxLen];
				NStr::CStr Text = fg_FormatYamlScalar(Buffer, _Value);
				if (_Value.f_IsFloat())
					Text = fg_FormatYamlFloat(_Value.f_Float(), _Flags);
				else if (Text.f_IsEmpty())
				{
					if constexpr
					(
						requires
						{
							_Value.f_Binary();
						}
					)
					{
						Text = fg_Base64Encode(_Value.f_Binary());
					}
				}

				tf_CJson TextValue(Text);
				TextValue.f_Yaml().f_SetScalarStyle(_Value.f_Yaml().f_ScalarStyle());
				TextValue.f_Yaml().f_SetChompIndicator(_Value.f_Yaml().f_ChompIndicator());
				TextValue.f_Yaml().f_SetBlockIndentHint(_Value.f_Yaml().f_BlockIndentHint());
				TextValue.f_Yaml().f_SetLineComment(fg_TempCopy(_Value.f_Yaml().f_LineComment()));

				fg_GenerateYamlBlockScalar(o_String, TextValue, _Depth, _ParentDepth, _pPrettySeparator, o_pState);

				return;
			}
		}

		fg_GenerateYamlBlockScalar(o_String, _Value, _Depth, _ParentDepth, _pPrettySeparator, o_pState);
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState, typename tf_FEndKeyLine>
	inline_never auto fg_GenerateYamlBlockCollectionNode
		(
			tf_CStr &o_String
			, tf_CJson const &_Value
			, umint _Depth
			, EYamlBlockPosition _Position
			, bool _bAfterKeyComment
			, tf_FEndKeyLine const &_fEndKeyLine
			, ch8 const *_pPrettySeparator
			, EJsonDialectFlag _Flags
			, tf_CGenerationState *o_pState
		)
		-> void
	{
		if constexpr (!tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (_Position != EYamlBlockPosition::mc_Root)
				_fEndKeyLine();

			fg_GenerateYamlBlockCollection(o_String, _Value, _Position == EYamlBlockPosition::mc_Root ? 0 : _Depth + 1, _pPrettySeparator, _Flags, o_pState);
		}
		else
		{
			auto const &Yaml = _Value.f_Yaml();
			bool bUserType = !_Value.f_IsObject() && !_Value.f_IsArray();
			bool bHasTag = bUserType || (Yaml.f_HasTag() && fg_ShouldEmitYamlTag(_Value));
			bool bHasProperties = bHasTag || Yaml.f_HasAnchor();
			bool bBlockStyle = Yaml.f_NodeStyle() == EYamlNodeStyle_Block;

			// Properties after a key's line comment would become part of the comment.
			bool bOwnLine = false;
			switch (_Position)
			{
			case EYamlBlockPosition::mc_Root: break;
			case EYamlBlockPosition::mc_Sequence: bOwnLine = bUserType; break;
			case EYamlBlockPosition::mc_Mapping: bOwnLine = bHasProperties && (_bAfterKeyComment || (bBlockStyle && bHasTag)); break;
			}

			if (bOwnLine)
			{
				_fEndKeyLine();
				fg_AddYamlBlockIndent(o_String, _Depth + 1, _pPrettySeparator);
			}
			else if (bHasProperties && _Position != EYamlBlockPosition::mc_Root)
				o_String += ' ';

			if constexpr
			(
				requires
				{
					_Value.f_UserType();
				}
			)
			{
				if (bUserType)
					fg_GenerateYamlUserTypeProperties(o_String, _Value, o_pState);
			}

			if (!bUserType)
				fg_GenerateYamlMetadataPrefix(o_String, Yaml, o_pState, bHasTag, false);

			// A root collection without properties has no header line for a comment. Emit it before the collection.
			bool bCommentBeforeContent = _bAfterKeyComment && !bHasProperties;
			if (_Position == EYamlBlockPosition::mc_Root && !bHasProperties)
				fg_GenerateYamlBlockComment(o_String, fg_TrimYamlCommentStart(Yaml.f_LineComment()), 0, _pPrettySeparator);
			else if (!bCommentBeforeContent)
				fg_GenerateYamlLineComment(o_String, Yaml);

			if (bOwnLine || (_Position == EYamlBlockPosition::mc_Root && bHasProperties))
				o_String += '\n';
			else if (_Position != EYamlBlockPosition::mc_Root)
				_fEndKeyLine();

			// Keep the collection's comment separate from the key's line comment.
			if (bCommentBeforeContent)
				fg_GenerateYamlBlockComment(o_String, fg_TrimYamlCommentStart(Yaml.f_LineComment()), _Depth + 1, _pPrettySeparator);

			umint ContentDepth = 0;
			if (_Position != EYamlBlockPosition::mc_Root)
				ContentDepth = _Depth + 1;

			if constexpr
			(
				requires
				{
					_Value.f_UserType();
				}
			)
			{
				if (bUserType)
				{
					auto Payload = fg_GetYamlPayload(_Value.f_UserType());
					if ((bOwnLine || _Position == EYamlBlockPosition::mc_Root) && !Payload.f_IsArray())
						++ContentDepth;

					fg_GenerateYamlBlockCollection(o_String, Payload, ContentDepth, _pPrettySeparator, _Flags, o_pState);

					return;
				}
			}

			if (bOwnLine || (_Position == EYamlBlockPosition::mc_Root && bHasProperties))
				++ContentDepth;

			fg_GenerateYamlBlockCollection(o_String, _Value, ContentDepth, _pPrettySeparator, _Flags, o_pState);
		}
	}

	// Write the root or an entry of the collection at _Depth. A key with a line comment already includes its colon.
	// _fEndKeyLine terminates the indicator line and emits any intervening comments.
	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState, typename tf_FEndKeyLine>
	inline_always auto fg_GenerateYamlBlockValue
		(
			tf_CStr &o_String
			, tf_CJson const &_Value
			, umint _Depth
			, EYamlBlockPosition _Position
			, bool _bAfterKeyComment
			, tf_FEndKeyLine const &_fEndKeyLine
			, ch8 const *_pPrettySeparator
			, EJsonDialectFlag _Flags
			, tf_CGenerationState *o_pState
		)
		-> void
	{
		bool bRoot = _Position == EYamlBlockPosition::mc_Root;
		bool bWriteIndicator = !bRoot && !_bAfterKeyComment;
		auto fWriteIndicator = [&](bool _bSpace) inline_always_lambda
			{
				if (!bWriteIndicator)
					return;

				ch8 const *pIndicator = _Position == EYamlBlockPosition::mc_Mapping ? ": " : "- ";
				o_String.f_AddString(pIndicator, _bSpace ? 2 : 1);
			}
		;

		switch (fg_GetYamlBlockContent(_Value, !o_pState || o_pState->m_bAllowFlowStyle))
		{
		case EYamlBlockContent::mc_Collection:
			fWriteIndicator(false);
			fg_GenerateYamlBlockCollectionNode(o_String, _Value, _Depth, _Position, _bAfterKeyComment, _fEndKeyLine, _pPrettySeparator, _Flags, o_pState);

			return;
		case EYamlBlockContent::mc_Scalar:
			if (bRoot)
			{
				if (_Value.f_IsString() && !fg_IsYamlRootBlockScalarSafe(_Value.f_String()))
					break;

				fg_GenerateYamlBlockScalarNode(o_String, _Value, 0, -1, _pPrettySeparator, _Flags, o_pState);

				return;
			}

			if (_bAfterKeyComment || _Position == EYamlBlockPosition::mc_Sequence)
			{
				fWriteIndicator(false);
				_fEndKeyLine();
				fg_AddYamlBlockIndent(o_String, _Depth + 1, _pPrettySeparator);
				fg_GenerateYamlBlockScalarNode(o_String, _Value, _Depth + 1, smint(_Depth), _pPrettySeparator, _Flags, o_pState);
			}
			else
			{
				fWriteIndicator(true);
				fg_GenerateYamlBlockScalarNode(o_String, _Value, _Depth, smint(_Depth), _pPrettySeparator, _Flags, o_pState);
			}

			return;
		case EYamlBlockContent::mc_Inline: break;
		}

		bool bHasMetadata = false;
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			bHasMetadata = fg_HasYamlStringMetadata(_Value);

		if (_bAfterKeyComment)
		{
			_fEndKeyLine();

			// An omitted value already denotes null.
			if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			{
				if (_Value.f_IsNull() && !fg_HasYamlProperties(_Value) && _Value.f_Yaml().f_Alias().f_IsEmpty() && _Value.f_Yaml().f_LineComment().f_IsEmpty())
					return;
			}

			fg_AddYamlBlockIndent(o_String, _Depth + 1, _pPrettySeparator);
		}
		else
			fWriteIndicator(true);

		if (o_pState)
			o_pState->m_nFlowIndent = bRoot ? 0 : (_Depth + 1) * o_pState->m_nIndentWidth;

		fg_GenerateYamlNode(o_String, _Value, _Flags, o_pState, EYamlFlowComments::mc_None);

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (bHasMetadata)
				fg_GenerateYamlLineComment(o_String, _Value.f_Yaml());
		}

		o_String += '\n';
	}

	template <typename tf_CStr, typename tf_CArray, typename tf_CGenerationState>
	void fg_GenerateYamlBlockSequence(tf_CStr &o_String, tf_CArray const &_Array, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		for (auto const &Child : _Array)
		{
			constexpr bool c_bMetadata = NTraits::TCRemoveReferenceAndQualifiers<decltype(Child)>::mc_bPreserveYamlMetadata;
			bool bMetadata = false;
			if constexpr (c_bMetadata)
			{
				bMetadata = fg_HasYamlStringMetadata(Child);
				if (bMetadata && !Child.f_Yaml().f_LeadingComment().f_IsEmpty())
					fg_GenerateYamlEntryComment(o_String, Child.f_Yaml().f_LeadingComment(), _Depth, _pPrettySeparator, o_pState);

				if (o_pState)
					o_pState->m_BlockEnd = EYamlBlockEnd::mc_Other;
			}

			fg_AddYamlBlockIndent(o_String, _Depth, _pPrettySeparator);

			auto fEndLine = [&]
				{
					o_String += '\n';
				}
			;

			fg_GenerateYamlBlockValue(o_String, Child, _Depth, EYamlBlockPosition::mc_Sequence, false, fEndLine, _pPrettySeparator, _Flags, o_pState);

			if constexpr (c_bMetadata)
			{
				if (bMetadata && !Child.f_Yaml().f_TrailingComment().f_IsEmpty())
					fg_GenerateYamlEntryComment(o_String, Child.f_Yaml().f_TrailingComment(), _Depth, _pPrettySeparator, o_pState);
			}
		}
	}

	template <typename tf_CStr, typename tf_CObject, typename tf_CGenerationState>
	void fg_GenerateYamlBlockObject(tf_CStr &o_String, tf_CObject const &_Object, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		constexpr bool c_bMetadata = tf_CObject::mc_bPreserveYamlMetadata;

		for (auto const &Child : _Object)
		{
			bool bKeyMetadata = false;
			bool bValueMetadata = false;
			bool bValueCommentAfterKey = false;
			if constexpr (c_bMetadata)
			{
				bKeyMetadata = fg_HasYamlKeyStringMetadata(Child);
				bValueMetadata = fg_HasYamlStringMetadata(Child.f_Value());
				if (bKeyMetadata || bValueMetadata)
				{
					// Identical leading comments represent a single comment shared by the key and value.
					auto const &KeyComment = Child.f_KeyYaml().f_LeadingComment();
					auto const &ValueComment = Child.f_Value().f_Yaml().f_LeadingComment();
					if (!KeyComment.f_IsEmpty())
						fg_GenerateYamlEntryComment(o_String, KeyComment, _Depth, _pPrettySeparator, o_pState);

					if (!ValueComment.f_IsEmpty() && ValueComment != KeyComment)
					{
						bValueCommentAfterKey = !Child.f_KeyYaml().f_LineComment().f_IsEmpty();
						if (!bValueCommentAfterKey && KeyComment.f_IsEmpty())
							fg_GenerateYamlEntryComment(o_String, ValueComment, _Depth, _pPrettySeparator, o_pState);
						else if (!bValueCommentAfterKey)
						{
							// A blank line would attach the earlier comment to the previous entry.
							for (auto const &Line : ValueComment.template f_Split<true>("\n"))
								fg_GenerateYamlBlockComment(o_String, fg_TrimYamlCommentStart(Line), _Depth, _pPrettySeparator);
						}
					}
				}

				if (o_pState)
					o_pState->m_BlockEnd = EYamlBlockEnd::mc_Other;
			}

			fg_AddYamlBlockIndent(o_String, _Depth, _pPrettySeparator);

			bool bExplicitKey = fg_YamlKeyNeedsIndicator<tf_CObject>(Child, o_pState);
			if (bExplicitKey)
				o_String += "? ";

			bool bAlias = fg_GenerateYamlKey<tf_CObject>(o_String, Child, o_pState);

			if (bExplicitKey)
			{
				o_String += '\n';
				fg_AddYamlBlockIndent(o_String, _Depth, _pPrettySeparator);
			}
			else if (bAlias)
				o_String += ' ';

			bool bKeyLineComment = false;
			if constexpr (c_bMetadata)
			{
				bKeyLineComment = bKeyMetadata && !Child.f_KeyYaml().f_LineComment().f_IsEmpty();
				if (bKeyLineComment)
				{
					o_String += ':';
					fg_GenerateYamlLineComment(o_String, Child.f_KeyYaml());
				}
			}

			auto fEndKeyLine = [&]
				{
					o_String += '\n';

					if constexpr (c_bMetadata)
					{
						if (bValueCommentAfterKey)
						{
							// Indent at least two spaces beyond the key so this remains a leading comment even if the null value is omitted.
							umint CommentDepth = _pPrettySeparator[0] && _pPrettySeparator[1] ? _Depth + 1 : _Depth + 2;
							fg_GenerateYamlBlockComment(o_String, fg_YamlCommentAtNodeIndent(Child.f_Value().f_Yaml().f_LeadingComment()), CommentDepth, _pPrettySeparator);
						}
					}
				}
			;

			fg_GenerateYamlBlockValue(o_String, Child.f_Value(), _Depth, EYamlBlockPosition::mc_Mapping, bKeyLineComment, fEndKeyLine, _pPrettySeparator, _Flags, o_pState);

			if constexpr (c_bMetadata)
			{
				if (bValueMetadata && !Child.f_Value().f_Yaml().f_TrailingComment().f_IsEmpty())
					fg_GenerateYamlEntryComment(o_String, Child.f_Value().f_Yaml().f_TrailingComment(), _Depth, _pPrettySeparator, o_pState);
			}
		}
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlBlockCollection(tf_CStr &o_String, tf_CJson const &_Value, umint _Depth, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		auto DepthScope = fg_EnterYamlCollectionGeneration(o_pState);

		bool bObject = _Value.f_IsObject();
		if (bObject ? _Value.f_Object().f_IsEmpty() : _Value.f_Array().f_IsEmpty())
		{
			fg_AddYamlBlockIndent(o_String, _Depth, _pPrettySeparator);
			o_String += bObject ? "{}\n" : "[]\n";
		}
		else if (bObject)
			fg_GenerateYamlBlockObject(o_String, _Value.f_Object(), _Depth, _pPrettySeparator, _Flags, o_pState);
		else
			fg_GenerateYamlBlockSequence(o_String, _Value.f_Array(), _Depth, _pPrettySeparator, _Flags, o_pState);
	}

	template <typename tf_CStr, typename tf_CJson, typename tf_CGenerationState>
	void fg_GenerateYamlBlockRoot(tf_CStr &o_String, tf_CJson const &_Value, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags, tf_CGenerationState *o_pState)
	{
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			fg_GenerateYamlBlockComment(o_String, _Value.f_Yaml().f_LeadingComment(), 0, _pPrettySeparator);

		auto fEndLine = []
			{
			}
		;

		fg_GenerateYamlBlockValue(o_String, _Value, 0, EYamlBlockPosition::mc_Root, false, fEndLine, _pPrettySeparator, _Flags, o_pState);

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			fg_GenerateYamlEntryComment(o_String, _Value.f_Yaml().f_TrailingComment(), 0, _pPrettySeparator, o_pState);
	}

	inline void fg_CheckYamlBlockSeparator(ch8 const *_pSeparator)
	{
		auto pSeparator = _pSeparator;
		while (*pSeparator == ' ')
			++pSeparator;

		if (*pSeparator || pSeparator == _pSeparator)
			DMibError("Use one or more spaces for YAML block indentation");
	}

	template <typename tf_CParseContext, typename tf_CSink, typename tf_CJson>
	void fg_GenerateYamlDocument(tf_CSink &o_Sink, tf_CJson const &_Value, ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags)
	{
		TCYamlGenerationState<tf_CJson> GenerationState;
		GenerationState.m_nIndentWidth = _pPrettySeparator ? umint(NStr::fg_StrLen(_pPrettySeparator)) : 2;
		GenerationState.m_nMaxDepth = tf_CParseContext::mc_nMaxDepth;
		GenerationState.m_bAllowFlowStyle = tf_CParseContext::mc_bAllowFlowStyle;

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			fg_PrepassYamlGenerationValue(GenerationState, _Value);
			GenerationState.m_pDocumentTagHandles = &_Value.f_Yaml().f_DocumentTagHandles();
		}

		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			bool bEmittedDirective = false;

			for (auto const &Handle : _Value.f_Yaml().f_DocumentTagHandles().f_Entries())
			{
				if (!fg_IsYamlTagHandle(Handle.f_Key()) || Handle.f_Value().f_IsEmpty())
					DMibError("A YAML %TAG directive requires a valid handle and a nonempty prefix");

				{
					auto ColorScope = fg_YamlColorScope(o_Sink, EYamlColorToken_Metadata);

					o_Sink += "%TAG ";
					o_Sink += Handle.f_Key();
					o_Sink += ' ';
					fg_GenerateYamlTagText(o_Sink, Handle.f_Value(), true, true);
				}
				o_Sink += '\n';
				bEmittedDirective = true;
			}

			if (bEmittedDirective)
			{
				{
					auto ColorScope = fg_YamlColorScope(o_Sink, EYamlColorToken_Metadata);

					o_Sink += "---";
				}
				o_Sink += '\n';
			}
		}

		ch8 const *pBlockSeparator = nullptr;
		if constexpr (tf_CParseContext::mc_bAllowBlockStyle)
		{
			if (_pPrettySeparator)
				fg_CheckYamlBlockSeparator(_pPrettySeparator);

			pBlockSeparator = _pPrettySeparator;
			if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
			{
				if (!pBlockSeparator && _Value.f_Yaml().f_NodeStyle() == EYamlNodeStyle_Block)
					pBlockSeparator = "  ";
			}
		}

		if constexpr (tf_CParseContext::mc_bCustomGenerate)
		{
			// The hook gets a null separator if the root records flow style and the context allows it.
			// The default writer's use of [] and {} for empty collections does not affect this choice.
			ch8 const *pHookSeparator = pBlockSeparator;
			if constexpr (tf_CJson::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bAllowFlowStyle)
			{
				if (_Value.f_Yaml().f_NodeStyle() == EYamlNodeStyle_Flow)
					pHookSeparator = nullptr;
			}

			if (tf_CParseContext::template fs_GenerateValue<tf_CParseContext>(o_Sink, _Value, 0, pHookSeparator, _Flags))
				return;
		}

		if constexpr (tf_CParseContext::mc_bAllowBlockStyle)
		{
			if (pBlockSeparator)
			{
				fg_GenerateYamlBlockRoot(o_Sink, _Value, pBlockSeparator, _Flags, &GenerationState);

				return;
			}
		}

		fg_GenerateYamlNode(o_Sink, _Value, _Flags, &GenerationState);
	}
}
