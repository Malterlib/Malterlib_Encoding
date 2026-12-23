// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

namespace NMib::NEncoding::NYaml
{
	// EJSON stores a user type payload as JSON. Nested objects can use YAML tags only if parsing them restores the same JSON.
	template <typename tf_CJson>
	bool fg_IsYamlTaggedPayloadObject(tf_CJson const &_Object)
	{
		auto iMember = _Object.f_Object().f_OrderedIterator();
		if (!iMember || !iMember->f_Name().f_StartsWith("$"))
			return false;

		// A recorded key style identifies a literal mapping. Replacing it with a tagged node would lose that style.
		if constexpr (tf_CJson::mc_bPreserveYamlMetadata)
		{
			if (iMember->f_KeyYaml().f_ScalarStyle() != EYamlScalarStyle_Unspecified)
				return false;
		}

		auto const &Name = iMember->f_Name();
		auto const &Value = iMember->f_Value();
		++iMember;

		if (!iMember)
		{
			if (Name == CEJsonConstStrings::mc_Date)
			{
				if (Value.f_IsNull())
					return true;

				return Value.f_IsInteger() && NTime::CTimeConvert(NTime::CTimeConvert::fs_FromUnixMilliseconds(Value.f_Integer())).f_UnixMilliseconds() == Value.f_Integer();
			}

			if (Name != CEJsonConstStrings::mc_Binary || !Value.f_IsString())
				return false;

			// Only canonical Base64 survives decoding and re-encoding unchanged.
			auto const &Text = Value.f_String();
			umint nCharacters = Text.f_GetLen();
			while (nCharacters && Text.f_GetLen() - nCharacters < 2 && Text[nCharacters - 1] == '=')
				--nCharacters;

			for (umint iCharacter = 0; iCharacter < nCharacters; ++iCharacter)
			{
				auto Character = Text[iCharacter];
				if (!NStr::fg_CharIsAnsiAlphabetical(Character) && !NStr::fg_CharIsNumber(Character) && Character != '+' && Character != '/')
					return false;
			}

			if (Text.f_GetLen() % 4)
				return false;

			NContainer::CByteVector Binary;
			fg_Base64Decode(Text, Binary);

			return fg_Base64Encode(Binary) == Text;
		}

		if (Name != CEJsonConstStrings::mc_Type || !Value.f_IsString() || iMember->f_Name() != CEJsonConstStrings::mc_Value)
			return false;

		// An undefined payload would need a second tag on the same node.
		if (!iMember->f_Value().f_IsValid())
			return false;

		++iMember;

		return !iMember && !Value.f_String().f_IsEmpty() && !fg_IsYamlCoreSchemaTag(Value.f_String());
	}

	template <typename tf_CEJson, typename tf_CJson>
	void fg_SetYamlPayloadObject(tf_CEJson &o_Value, tf_CJson const &_Object);

	template <typename tf_CEJson, typename tf_CJson>
	void fg_SetYamlPayload(tf_CEJson &o_Value, tf_CJson const &_Payload)
	{
		switch (_Payload.f_Type())
		{
		case EJsonType_Null: o_Value = nullptr; break;
		case EJsonType_String: o_Value = _Payload.f_String(); break;
		case EJsonType_Integer: o_Value = _Payload.f_Integer(); break;
		case EJsonType_Float: o_Value = _Payload.f_Float(); break;
		case EJsonType_Boolean: o_Value = _Payload.f_Boolean(); break;
		case EJsonType_Array:
			o_Value = EJsonType_Array;
			for (auto const &Entry : _Payload.f_Array())
				fg_SetYamlPayload(o_Value.f_Insert(), Entry);

			break;
		case EJsonType_Object:
			if (fg_IsYamlTaggedPayloadObject(_Payload))
			{
				o_Value = tf_CEJson::fs_FromJson(_Payload);

				return;
			}

			fg_SetYamlPayloadObject(o_Value, _Payload);

			return;
		default: break;
		}

		NEncoding::NPrivate::fg_CopyEJsonValueTrivia(o_Value, _Payload);
	}

	template <typename tf_CEJson, typename tf_CJson>
	void fg_SetYamlPayloadObject(tf_CEJson &o_Value, tf_CJson const &_Object)
	{
		o_Value = EJsonType_Object;
		for (auto iMember = _Object.f_Object().f_OrderedIterator(); iMember; ++iMember)
		{
			auto &Entry = o_Value.f_Object().f_CreateMemberEntry(iMember->f_Name());
			NEncoding::NPrivate::fg_CopyEJsonEntryTrivia(Entry, *iMember);

			// Preserve the object inside $escape even when its keys match an EJSON type.
			if (iMember->f_Name() == CEJsonConstStrings::mc_Escape && iMember->f_Value().f_IsObject())
				fg_SetYamlPayloadObject(Entry.f_Value(), iMember->f_Value());
			else
				fg_SetYamlPayload(Entry.f_Value(), iMember->f_Value());
		}

		NEncoding::NPrivate::fg_CopyEJsonValueTrivia(o_Value, _Object);
	}

	// The outer node already carries the user type tag, so an object at the payload root must stay a mapping.
	template <typename tf_CUserType>
	auto fg_GetYamlPayload(tf_CUserType const &_UserType) -> TCEJsonUserTypeValueYamlType<tf_CUserType>
	{
		TCEJsonUserTypeValueYamlType<tf_CUserType> Value;
		if (_UserType.m_Value.f_IsObject())
			fg_SetYamlPayloadObject(Value, _UserType.m_Value);
		else
			fg_SetYamlPayload(Value, _UserType.m_Value);

		return Value;
	}

	// Preserve literal payload objects without adding $escape. Only dates, binary values and nested user types need EJSON wrappers.
	// The $date wrapper cannot preserve submillisecond precision.
	template <typename tf_CJson, typename tf_CEJson>
	void fg_SetYamlPayloadJson(tf_CJson &o_Payload, tf_CEJson &&_Value)
	{
		switch (_Value.f_EType())
		{
		case EEJsonType_Object:
			o_Payload = EJsonType_Object;
			for (auto iMember = _Value.f_Object().f_OrderedIterator(); iMember; ++iMember)
			{
				auto &Entry = o_Payload.f_Object().f_CreateMemberEntry(iMember->f_Name());
				NEncoding::NPrivate::fg_MoveEJsonEntryTrivia(Entry, *iMember);
				fg_SetYamlPayloadJson(Entry.f_Value(), fg_Move(iMember->f_Value()));
			}

			break;
		case EEJsonType_Array:
			o_Payload = EJsonType_Array;
			for (auto &Entry : _Value.f_Array())
				fg_SetYamlPayloadJson(o_Payload.f_Insert(), fg_Move(Entry));

			break;
		default:
			o_Payload = fg_Move(_Value).f_ToJson();

			return;
		}

		NEncoding::NPrivate::fg_MoveEJsonValueTrivia(o_Payload, _Value);
	}

	// The resolved tags !abc and abc both name the EJSON type abc. Preserving the distinction requires tag metadata.
	inline NStr::CStr fg_GetYamlUserTypeName(NStr::CStr const &_TagResolved)
	{
		return _TagResolved.f_StartsWith("!") && _TagResolved.f_FindChar(':') < 0 ? _TagResolved.f_Extract(1) : _TagResolved;
	}

	template <typename tf_CValue>
	void fg_SetYamlUserType(tf_CValue &o_Value, NStr::CStr const &_TagResolved)
	{
		if constexpr
		(
			requires
			{
				o_Value.f_UserType();
			}
		)
		{
			auto Payload = fg_Move(o_Value);
			o_Value = tf_CValue();

			auto &UserType = o_Value.f_UserType();
			UserType.m_Type = fg_GetYamlUserTypeName(_TagResolved);
			fg_SetYamlPayloadJson(UserType.m_Value, fg_Move(Payload));
		}
	}
}
