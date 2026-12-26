// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include <Mib/Core/Core>
#include <Mib/Storage/Variant>
#include <Mib/CommandLine/AnsiEncoding>

namespace NMib::NEncoding
{
	enum class EJsonContainerFlag : uint32
	{
		mc_None                   = 0
		, mc_Ordered              = DMibBit(0)
		, mc_PreserveComments     = DMibBit(1)
		, mc_PreserveYamlMetadata = DMibBit(2)
	};

	template <EJsonContainerFlag t_ContainerFlags>
	struct TCJsonContainerFlagTraits
	{
		static constexpr EJsonContainerFlag mc_ContainerFlags = t_ContainerFlags;
		static constexpr bool mc_bOrdered = (t_ContainerFlags & EJsonContainerFlag::mc_Ordered) != EJsonContainerFlag::mc_None;
		static constexpr bool mc_bPreserveComments = (t_ContainerFlags & EJsonContainerFlag::mc_PreserveComments) != EJsonContainerFlag::mc_None;
		static constexpr bool mc_bPreserveYamlMetadata = (t_ContainerFlags & EJsonContainerFlag::mc_PreserveYamlMetadata) != EJsonContainerFlag::mc_None;
		static_assert(!mc_bPreserveComments || !mc_bPreserveYamlMetadata, "JSON comment trivia and YAML metadata preservation are mutually exclusive");
	};

	namespace NPrivate
	{
		template <template <typename t_CParent> class t_TCValue, typename t_CTypes, EJsonContainerFlag t_ContainerFlags>
		struct TCJsonValueBase;
		struct CJsonExtraTypes;
	}

	template <typename t_CJsonValue, EJsonContainerFlag t_ContainerFlags>
	struct TCJsonObject;
	template <typename t_CParent>
	struct TCJsonValue;
	template <typename t_CParent>
	struct TCEJsonValue;
}

#include "Malterlib_Encoding_Json_InternalBase.h"
#include "Malterlib_Encoding_Json_Trivia.h"

#define DMibEncodingJsonExternTemplate

namespace NMib::NEncoding
{
	enum EJsonType : uint8
	{
		EJsonType_Invalid = 0
		, EJsonType_Null
		, EJsonType_String
		, EJsonType_Integer
		, EJsonType_Float
		, EJsonType_Boolean
		, EJsonType_Object
		, EJsonType_Array
		, EJsonType_Max   = 32
	};

	enum EJsonDialectFlag : uint32
	{
		EJsonDialectFlag_None                 = 0
		, EJsonDialectFlag_AllowUndefined     = DMibBit(0)
		, EJsonDialectFlag_AllowInvalidFloat  = DMibBit(1)
		, EJsonDialectFlag_HighPrecisionFloat = DMibBit(2)
		, EJsonDialectFlag_TrimWhitespace     = DMibBit(3)

		, EJsonDialectFlag_All = EJsonDialectFlag_AllowUndefined | EJsonDialectFlag_AllowInvalidFloat | EJsonDialectFlag_HighPrecisionFloat | EJsonDialectFlag_TrimWhitespace

		, EJsonDialectFlag_Internal_InEscapeGenerate = DMibBit(20)
	};

	template <typename t_CJsonValue, EJsonContainerFlag t_ContainerFlags>
	struct TCJsonObject;

	// Forward declarations for destructive iteration types (ordered mode only)
	// Full definitions are after TCJsonObject
	template <typename t_CJsonObject>
	struct TCJsonObjectEntryHandle;

	template <typename t_CJsonObject>
	struct TCJsonOrderedDestructiveIterator;

	template <typename t_CJsonObject>
	struct TCJsonSortedDestructiveIterator;

	template <typename t_CParent>
	struct TCJsonValue : public t_CParent
	{
	protected:
		template <typename t_CJsonValue2, EJsonContainerFlag t_ContainerFlags2>
		friend struct TCJsonObject;

		template <template <typename t_CParent2> class t_TCValue2, typename t_CTypes2, EJsonContainerFlag t_ContainerFlags2>
		friend struct NPrivate::TCJsonValueBase;

		using CValue = typename t_CParent::CValue;
		struct CDummy
		{
		};

	public: // NOLINT(malterlib-member-order): the public declarations use CValue and CDummy
		using CObject = TCJsonObject<CValue, t_CParent::mc_ContainerFlags>;
		using CArray = NContainer::TCVector<CValue>;

		struct CKeyValue
		{
			NStr::CStr m_Key;
			CValue m_Value;
		};

		struct CKey
		{
			CKey();
			CKey(CKey &&_Other);
			inline_always CKeyValue operator = (CValue &&_Value) &&;
			inline_always CKeyValue operator = (CValue const &_Value) &&;
			inline_always CKeyValue operator = (std::initializer_list<CVoidTag> const &_Initializer) &&;

			NStr::CStr m_Key;

		private:
			CKey(CKey const &_Other);
		};

		struct CFormatOptions
		{
			ch8 m_PrettySeparator[32] = "\t";
		};

		template <typename tf_CType>
		TCJsonValue(tf_CType &&_Type)
			requires
			(
				NTraits::cIsPlacementNewConstructibleWith<t_CParent, tf_CType &&>
				&& !NPrivate::TCIsTCJsonValue<NTraits::TCRemoveReferenceAndQualifiers<tf_CType>>::mc_Value
				&& !NPrivate::TCIsTCEJsonValue<NTraits::TCRemoveReferenceAndQualifiers<tf_CType>>::mc_Value
			)
		;
		TCJsonValue();
		TCJsonValue(TCJsonValue const &_Other);
		TCJsonValue(TCJsonValue &&_Other);
		TCJsonValue(TCJsonValue const &&_Other);
		TCJsonValue(EJsonType _Type);
		TCJsonValue(ch8 const *_pValue);

		template <typename ...tfp_CValues>
		TCJsonValue(tfp_CValues && ...p_Values)
			requires ((NTraits::cIsSame<NTraits::TCRemoveReferenceAndQualifiers<tfp_CValues>, CKeyValue> && (sizeof...(p_Values) > 0)) && ...)
		;

		TCJsonValue(NContainer::CSecureByteVector const &_Value) = delete;
		TCJsonValue(NContainer::CSecureByteVector &_Value) = delete;
		TCJsonValue(NContainer::CSecureByteVector &&_Value) = delete;

		template <typename tf_CType>
		auto operator = (tf_CType &&_Value) -> TCEnableIf<!NTraits::cIsSame<decltype(this->mp_Value = fg_Forward<tf_CType>(_Value)), CDummy>, CValue> &;

		CValue &operator = (NContainer::CSecureByteVector const &_Value) = delete;
		CValue &operator = (NContainer::CSecureByteVector &_Value) = delete;
		CValue &operator = (NContainer::CSecureByteVector &&_Value) = delete;

		template <typename tf_CParent>
		static TCJsonValue fs_FromCompatible(TCJsonValue<tf_CParent> const &_Other);
		template <typename tf_CParent>
		static TCJsonValue fs_FromCompatible(TCJsonValue<tf_CParent> &&_Other);
		template <typename tf_CParent>
		static TCJsonValue fs_FromCompatible(TCJsonValue<tf_CParent> const &&_Other);

		CValue &operator = (TCJsonValue const &_Value);
		CValue &operator = (TCJsonValue &&_Value);
		CValue &operator = (pfp64 _Value);
		CValue &operator = (pfp32 _Value);
		CValue &operator = (fp32 _Value);
		CValue &operator = (bool _bValue);
		CValue &operator = (EJsonType _Type);
		CValue &operator = (ch8 const *_pValue);

		bool operator == (TCJsonValue const &_Right) const noexcept;
		COrdering_Partial operator <=> (TCJsonValue const &_Right) const noexcept;

		EJsonType f_Type() const;
		void f_SetType(EJsonType _Type);

		bool f_IsValid() const;
		bool f_IsNull() const;
		bool f_IsString() const;
		bool f_IsStringArray() const;
		bool f_IsInteger() const;
		bool f_IsFloat() const;
		bool f_IsBoolean() const;
		bool f_IsObject() const;
		bool f_IsArray() const;

		DMibReturnsPart() NStr::CStr const &f_String() const;
		DMibReturnsPart() NStr::CStr &f_String();
		DMibReturnsPart() int64 const &f_Integer() const;
		int64 &f_Integer();
		DMibReturnsPart() fp64 const &f_Float() const;
		fp64 &f_Float();
		DMibReturnsPart() bool const &f_Boolean() const;
		bool &f_Boolean();
		DMibReturnsPart() CObject const &f_Object() const;
		DMibReturnsPart() CObject &f_Object();
		DMibReturnsPart() NContainer::TCVector<CValue> const &f_Array() const;
		DMibReturnsPart() NContainer::TCVector<CValue> &f_Array();
		NContainer::TCVector<NStr::CStr> f_StringArray() const &;
		NContainer::TCVector<NStr::CStr> f_StringArray() &&;

		NStr::CStr f_AsString() const;
		int64 f_AsInteger() const;
		fp64 f_AsFloat() const;
		bool f_AsBoolean() const;

		NStr::CStr f_AsString(NStr::CStr const &_Default) const;
		int64 f_AsInteger(int64 _Default) const;
		fp64 f_AsFloat(fp64 _Default) const;
		bool f_AsBoolean(bool _bDefault) const;

		//
		// Object helpers
		// ==============
		DMibReturnsPart() CValue const *f_GetMember(NStr::CStr const &_Name) const;
		DMibReturnsPart() CValue *f_GetMember(NStr::CStr const &_Name);
		DMibReturnsPart() CValue const *f_GetMember(NStr::CStr const &_Name, EJsonType _Type) const;
		DMibReturnsPart() CValue *f_GetMember(NStr::CStr const &_Name, EJsonType _Type);
		DMibReturnsPart() CValue &operator [] (NStr::CStr const &_Name);
		DMibReturnsPart() CValue const &operator [] (NStr::CStr const &_Name) const;
		DMibReturnsPart() CValue &operator () (NStr::CStr const &_Name);
		bool f_RemoveMember(NStr::CStr const &_Name);
		CValue f_GetMemberValue(NStr::CStr const &_Name, CValue const &_Default) const;
		CValue f_GetMemberValue(NStr::CStr const &_Name, CValue &&_Default) const;
		void f_SortObjectsLexicographically()
			requires (!CValue::mc_bPreserveComments)
		;

		//
		// Array helpers
		// =============
		umint f_GetLen() const;
		void f_SetLen(umint _Len);

		template <typename tf_CType>
		DMibReturnsPart() CValue &f_Insert(tf_CType &&_Value);
		DMibReturnsPart() CValue &f_Insert();
		DMibReturnsPart() CValue const &operator [] (umint _Index) const;
		DMibReturnsPart() CValue &operator [] (umint _Index);

		//
		// Formatting
		// ==============

		template <typename tf_COption>
		bool f_FormatParseOption(CFormatOptions &_Options, tf_COption &_Option) const;
		template <typename tf_CFormatInto, typename tf_CFormatOptions>
		void f_Format(tf_CFormatInto &o_FormatInto, tf_CFormatOptions const &_Options) const;

		//
		// Parsing/generating
		// ==============

		template <typename tf_CParseContext>
		static CValue fs_FromString(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		template <typename tf_CParseContext>
		NStr::CStr f_ToString(ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		template <typename tf_CParseContext>
		NStr::CStr f_ToStringColored(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;

		static CValue fs_FromString(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringStrict(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringJsonC(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringJson5(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		template <typename tf_CParseContext>
		static CValue fs_FromStringYaml(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringYaml(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringYamlBlock(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);
		static CValue fs_FromStringYamlFlow(NStr::CStr const &_String, NStr::CStr const &_FileName = {}, EJsonDialectFlag _Flags = EJsonDialectFlag_None);

		NStr::CStr f_ToString(ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringJsonC(ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringJson5(ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		template <typename tf_CParseContext>
		NStr::CStr f_ToStringYamlContext(ch8 const *_pPrettySeparator = "  ", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringYaml(ch8 const *_pPrettySeparator = "  ", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringYamlFlow(ch8 const *_pPrettySeparator = nullptr, EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;

		NStr::CStr f_ToStringColored(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringColoredJsonC(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringColoredJson5(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "\t", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		template <typename tf_CParseContext>
		NStr::CStr f_ToStringColoredYamlContext(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "  ", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringColoredYaml(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = "  ", EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;
		NStr::CStr f_ToStringColoredYamlFlow(NCommandLine::EAnsiEncodingFlag _AnsiFlags, ch8 const *_pPrettySeparator = nullptr, EJsonDialectFlag _Flags = EJsonDialectFlag_None) const;

	protected:
		template <typename tf_CParent>
		explicit TCJsonValue(TCJsonValue<tf_CParent> const &_Other);
		template <typename tf_CParent>
		explicit TCJsonValue(TCJsonValue<tf_CParent> &&_Other);
		template <typename tf_CParent>
		explicit TCJsonValue(TCJsonValue<tf_CParent> const &&_Other);

		inline_always void fp_CheckType(EJsonType _Type) const;
		inline_always void fp_PromoteType(EJsonType _Type);
	};

	template <typename t_CJsonValue, EJsonContainerFlag t_ContainerFlags>
	struct TCJsonObject
	{
		using CObjectEntry = NPrivate::TCObjectEntry<t_CJsonValue, t_ContainerFlags>;

		static constexpr EJsonContainerFlag mc_ContainerFlags = t_ContainerFlags;
		static constexpr bool mc_bOrdered = TCJsonContainerFlagTraits<t_ContainerFlags>::mc_bOrdered;
		static constexpr bool mc_bPreserveComments = TCJsonContainerFlagTraits<t_ContainerFlags>::mc_bPreserveComments;
		static constexpr bool mc_bPreserveYamlMetadata = TCJsonContainerFlagTraits<t_ContainerFlags>::mc_bPreserveYamlMetadata;

	private:
		template <typename t_CJsonValue2, EJsonContainerFlag t_ContainerFlags2>
		friend struct TCJsonObject;

		template <typename> friend struct TCJsonObjectEntryHandle;
		template <typename> friend struct TCJsonOrderedDestructiveIterator;
		template <typename> friend struct TCJsonSortedDestructiveIterator;

		using CCompare = typename NPrivate::CObjectEntryBase::CCompare;

		using CObjects = TCConditional<mc_bOrdered, NContainer::TCLinkedList<CObjectEntry>, NContainer::TCMap<NStr::CStr, CObjectEntry>>;
		using CObjectsTree = TCConditional<mc_bOrdered, NIntrusive::TCAVLTree<&NPrivate::CObjectEntryBase::mp_Link, CCompare, NMemory::CDefaultAllocator, CObjectEntry>, CEmpty>;

	public: // NOLINT(malterlib-member-order): the public declarations use CCompare and CObjects
			// Type aliases for destructive iteration
			// Ordered mode: custom types that manage linked list + AVL tree
		using CObjectEntryHandle = TCConditional<mc_bOrdered, TCJsonObjectEntryHandle<TCJsonObject>, typename NContainer::TCMap<NStr::CStr, CObjectEntry>::CNodeHandle>;
		using COrderedDestructiveIterator = TCConditional
			<
				mc_bOrdered
				, TCJsonOrderedDestructiveIterator<TCJsonObject>
				, typename NContainer::TCMap<NStr::CStr, CObjectEntry>::CKeyValueIteratorBidirectionalDestructive
			>
		;
		using CSortedDestructiveIterator = TCConditional
			<
				mc_bOrdered
				, TCJsonSortedDestructiveIterator<TCJsonObject>
				, typename NContainer::TCMap<NStr::CStr, CObjectEntry>::CKeyValueIteratorBidirectionalDestructive
			>
		;

		TCJsonObject();
		~TCJsonObject();
		TCJsonObject(TCJsonObject const &_Other);
		TCJsonObject(TCJsonObject &&_Other);

		template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
		explicit TCJsonObject(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> const &_Other);
		template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
		explicit TCJsonObject(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> &&_Other);

		bool operator == (TCJsonObject const &_Right) const noexcept;
		COrdering_Partial operator <=> (TCJsonObject const &_Right) const noexcept;

		DMibReturnsPart() t_CJsonValue const *f_GetMember(NStr::CStr const &_Name) const;
		DMibReturnsPart() t_CJsonValue *f_GetMember(NStr::CStr const &_Name);
		DMibReturnsPart() t_CJsonValue const *f_GetMember(NStr::CStr const &_Name, EJsonType _Type) const;
		DMibReturnsPart() t_CJsonValue *f_GetMember(NStr::CStr const &_Name, EJsonType _Type);
		t_CJsonValue f_GetMemberValue(NStr::CStr const &_Name, t_CJsonValue const &_Default) const;
		t_CJsonValue f_GetMemberValue(NStr::CStr const &_Name, t_CJsonValue &&_Default) const;
		DMibReturnsPart() CObjectEntry &f_CreateMemberEntry(NStr::CStr const &_Name);
		DMibReturnsPart() CObjectEntry &f_CreateMemberEntry(NStr::CStr &&_Name);
		DMibReturnsPart() t_CJsonValue &f_CreateMember(NStr::CStr const &_Name);
		DMibReturnsPart() t_CJsonValue &f_CreateMember(NStr::CStr &&_Name);

		DMibReturnsPart() t_CJsonValue &operator [] (NStr::CStr const &_Name);
		DMibReturnsPart() t_CJsonValue const &operator [] (NStr::CStr const &_Name) const;
		DMibReturnsPart() t_CJsonValue &operator () (NStr::CStr const &_Name);

		bool f_RemoveMember(NStr::CStr const &_Name);
		void f_RemoveMember(typename CObjects::CIteratorConst &_Iterator)
			requires (mc_bOrdered)
		;
		void f_RemoveMember(typename CObjects::CIterator &_Iterator);
		void f_RemoveMember(typename NIntrusive::TCAVLTree<&NPrivate::CObjectEntryBase::mp_Link, CCompare, NMemory::CDefaultAllocator, CObjectEntry>::CIterator &_Iterator)
			requires (mc_bOrdered)
		;

		typename CObjects::CIteratorConst f_OrderedIterator() const;
		typename CObjects::CIterator f_OrderedIterator();

		typename NIntrusive::TCAVLTree<&NPrivate::CObjectEntryBase::mp_Link, CCompare, NMemory::CDefaultAllocator, CObjectEntry>::CIterator f_SortedIterator() const
			requires (mc_bOrdered)
		;

		template <typename tf_FOnObject>
		void f_ExtractAll(DMibRunsGivenFunctionInPlace tf_FOnObject &&_fOnObject);

		bool f_IsEmpty() const;

		template <typename tf_CStream>
		void f_Feed(tf_CStream &_Stream) const;
		template <typename tf_CStream>
		void f_Consume(tf_CStream &_Stream);
		void f_SortObjectsLexicographically()
			requires (!mc_bPreserveComments)
		;

		// Destructive iterator accessors (rvalue-qualified)
		COrderedDestructiveIterator f_OrderedDestructiveIterator() &&;
		CSortedDestructiveIterator f_SortedDestructiveIterator() &&;

		// Insert extracted entry (returns existing value if key exists)
		DMibReturnsPart() t_CJsonValue &f_Insert(CObjectEntryHandle &&_Handle);

		// Insert extracted entry, replacing value if key exists
		DMibReturnsPart() t_CJsonValue &f_InsertOrAssign(CObjectEntryHandle &&_Handle);

	private:
		using CJsonValue = t_CJsonValue;

		CObjects mp_Objects;
		DMibNoUniqueAddress DMibOwnsLinked CObjectsTree mp_ObjectTree;
	};

#ifndef DDocumentation_Doxygen
	template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
	constexpr inline_always auto begin(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> &_JsonObject);

	template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
	constexpr inline_always NContainer::CIteratorEndSentinel end(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> &_JsonObject);

	template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
	constexpr inline_always auto begin(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> const &_JsonObject);

	template <typename tf_CJsonValue, EJsonContainerFlag tf_ContainerFlags>
	constexpr inline_always NContainer::CIteratorEndSentinel end(TCJsonObject<tf_CJsonValue, tf_ContainerFlags> const &_JsonObject);
#endif

	///////////////////////////////////////////////////////////////////////////////////////////////
	// Destructive iteration and node extraction (ordered mode)
	///////////////////////////////////////////////////////////////////////////////////////////////

	// Entry handle for extracted entries (ordered mode only)
	template <typename t_CJsonObject>
	struct TCJsonObjectEntryHandle
	{
	private:
		template <typename> friend struct TCJsonOrderedDestructiveIterator;
		template <typename> friend struct TCJsonSortedDestructiveIterator;
		friend t_CJsonObject;

		using CJsonValue = typename t_CJsonObject::CJsonValue;

	public: // NOLINT(malterlib-member-order): the public declarations use CJsonValue
		TCJsonObjectEntryHandle() = default;
		TCJsonObjectEntryHandle(TCJsonObjectEntryHandle &&_Other) noexcept;
		TCJsonObjectEntryHandle(TCJsonObjectEntryHandle const &_Other) = delete;

		TCJsonObjectEntryHandle &operator = (TCJsonObjectEntryHandle &&_Other) noexcept;
		TCJsonObjectEntryHandle &operator = (TCJsonObjectEntryHandle const &_Other) = delete;

		[[nodiscard]] bool f_IsEmpty() const noexcept;
		[[nodiscard]] explicit operator bool () const noexcept;

		DMibReturnsPart() NStr::CStr &f_Name() noexcept;
		DMibReturnsPart() NStr::CStr const &f_Name() const noexcept;
		DMibReturnsPart() NStr::CStr &f_Key() noexcept;
		DMibReturnsPart() NStr::CStr const &f_Key() const noexcept;
		DMibReturnsPart() CJsonValue &f_Value() noexcept;
		DMibReturnsPart() CJsonValue const &f_Value() const noexcept;

	private:
		using CObjects = typename t_CJsonObject::CObjects;
		using CListHandle = typename CObjects::CNodeHandle;

		TCJsonObjectEntryHandle(CListHandle &&_ListHandle);

		CListHandle mp_ListHandle;
	};

	// Ordered destructive iterator (iterates in insertion order)
	template <typename t_CJsonObject>
	struct TCJsonOrderedDestructiveIterator
	{
	private:
		friend t_CJsonObject;

		using CObjectEntry = typename t_CJsonObject::CObjectEntry;
		using CObjectEntryHandle = TCJsonObjectEntryHandle<t_CJsonObject>;

	public: // NOLINT(malterlib-member-order): the public declarations use CObjectEntry and CObjectEntryHandle
		TCJsonOrderedDestructiveIterator(TCJsonOrderedDestructiveIterator &&_iOther) noexcept;
		TCJsonOrderedDestructiveIterator(TCJsonOrderedDestructiveIterator const &_iOther) = delete;
		~TCJsonOrderedDestructiveIterator();

		TCJsonOrderedDestructiveIterator &operator = (TCJsonOrderedDestructiveIterator const &_iOther) = delete;
		TCJsonOrderedDestructiveIterator &operator = (TCJsonOrderedDestructiveIterator &&_iOther) noexcept;

		explicit operator bool () const;
		DMibReturnsReachable() CObjectEntry *f_GetCurrent() const;
		DMibReturnsReachable() CObjectEntry *operator -> () const;
		DMibReturnsReachable() CObjectEntry &operator * () const;

		void operator ++ ();

		// Extract current entry and advance iterator
		CObjectEntryHandle f_ExtractNode();

	private:
		using CObjects = typename t_CJsonObject::CObjects;
		using CObjectsTree = typename t_CJsonObject::CObjectsTree;
		using CInnerIterator = typename CObjects::CIterator;

		TCJsonOrderedDestructiveIterator(t_CJsonObject &_Object);

		void fp_Clear();

		CInnerIterator mp_Iter;
		t_CJsonObject *mp_pObject;
	};

	// Sorted destructive iterator (iterates in sorted key order)
	template <typename t_CJsonObject>
	struct TCJsonSortedDestructiveIterator
	{
	private:
		friend t_CJsonObject;

		using CObjectEntry = typename t_CJsonObject::CObjectEntry;
		using CObjectEntryHandle = TCJsonObjectEntryHandle<t_CJsonObject>;

	public: // NOLINT(malterlib-member-order): the public declarations use CObjectEntry and CObjectEntryHandle
		TCJsonSortedDestructiveIterator(TCJsonSortedDestructiveIterator &&_iOther) noexcept;
		TCJsonSortedDestructiveIterator(TCJsonSortedDestructiveIterator const &_iOther) = delete;
		~TCJsonSortedDestructiveIterator();

		TCJsonSortedDestructiveIterator &operator = (TCJsonSortedDestructiveIterator const &_iOther) = delete;
		TCJsonSortedDestructiveIterator &operator = (TCJsonSortedDestructiveIterator &&_iOther) noexcept;

		explicit operator bool () const;
		DMibReturnsReachable() CObjectEntry *f_GetCurrent() const;
		DMibReturnsReachable() CObjectEntry *operator -> () const;
		DMibReturnsReachable() CObjectEntry &operator * () const;
		void operator ++ ();

		// Extract current entry and advance iterator
		CObjectEntryHandle f_ExtractNode();

	private:
		using CObjects = typename t_CJsonObject::CObjects;
		using CObjectsTree = typename t_CJsonObject::CObjectsTree;
		using CInnerIterator = typename CObjectsTree::CIterator;

		TCJsonSortedDestructiveIterator(t_CJsonObject &_Object);

		void fp_Clear();

		CInnerIterator mp_Iter;
		t_CJsonObject *mp_pObject;
	};

	template <typename tf_CJsonObject>
	bool fg_ValidateType(tf_CJsonObject const *_pObject, EJsonType _Type);

	NStr::CStr fg_JsonTypeToString(EJsonType _Type);
}

#include "Malterlib_Encoding_Json_Internal.h"
#include "Malterlib_Encoding_Json_Trivia.hpp"

namespace NMib::NEncoding
{
	template <template <typename t_CParent> class t_TCValue, typename t_CTypes, EJsonContainerFlag t_ContainerFlags>
	using TCJson = t_TCValue<NPrivate::TCJsonValueBase<t_TCValue, t_CTypes, t_ContainerFlags>>;

	using CJsonOrdered = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered>;
	using CJsonSorted = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_None>;
	using CJsonOrderedWithComments = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered | EJsonContainerFlag::mc_PreserveComments>;
	using CJsonSortedWithComments = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_PreserveComments>;
	using CJsonOrderedYaml = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered | EJsonContainerFlag::mc_PreserveYamlMetadata>;
	using CJsonSortedYaml = TCJson<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_PreserveYamlMetadata>;

#ifdef DMibEncodingJsonExternTemplate
	using CJsonValueBaseOrdered = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered>;
	using CJsonValueJsonOrdered = TCJsonValue<CJsonValueBaseOrdered>;

	using CJsonValueBaseSorted = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_None>;
	using CJsonValueJsonSorted = TCJsonValue<CJsonValueBaseSorted>;

	using CJsonValueBaseOrderedWithComments = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered | EJsonContainerFlag::mc_PreserveComments>;
	using CJsonValueJsonOrderedWithComments = TCJsonValue<CJsonValueBaseOrderedWithComments>;

	using CJsonValueBaseSortedWithComments = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_PreserveComments>;
	using CJsonValueJsonSortedWithComments = TCJsonValue<CJsonValueBaseSortedWithComments>;

	using CJsonValueBaseOrderedYaml = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_Ordered | EJsonContainerFlag::mc_PreserveYamlMetadata>;
	using CJsonValueJsonOrderedYaml = TCJsonValue<CJsonValueBaseOrderedYaml>;

	using CJsonValueBaseSortedYaml = NPrivate::TCJsonValueBase<TCJsonValue, NPrivate::CJsonExtraTypes, EJsonContainerFlag::mc_PreserveYamlMetadata>;
	using CJsonValueJsonSortedYaml = TCJsonValue<CJsonValueBaseSortedYaml>;
#endif
}

#include "Malterlib_Encoding_Json_Uninstantiated.hpp"

#ifdef DMibEncodingJsonExternTemplate
#	include "Malterlib_Encoding_Json_Instantiated.hpp"
#	include "Malterlib_Encoding_Json_InstantiatedSorted.hpp"
#	include "Malterlib_Encoding_Json_InstantiatedWithComments.hpp"
#	include "Malterlib_Encoding_Json_InstantiatedSortedWithComments.hpp"
#	include "Malterlib_Encoding_Json_InstantiatedYaml.hpp"
#	include "Malterlib_Encoding_Json_InstantiatedSortedYaml.hpp"
#else
#	include "Malterlib_Encoding_Json.hpp"
#endif

#include "Malterlib_Encoding_Json_Parse.h"

#ifndef DMibPNoShortCuts
using namespace NMib::NEncoding;
#endif
