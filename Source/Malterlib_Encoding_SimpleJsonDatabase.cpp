// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "Malterlib_Encoding_SimpleJsonDatabase.h"
#include <Mib/Concurrency/ConcurrencyManager>
#include <Mib/Concurrency/LogError>
#include <Mib/Cryptography/RandomID>

namespace NMib::NEncoding
{
	namespace
	{
		constexpr EJsonDialectFlag gc_JsonDialectFlags = EJsonDialectFlag_AllowUndefined | EJsonDialectFlag_AllowInvalidFloat | EJsonDialectFlag_HighPrecisionFloat;

		bool fg_IsYamlFile(NStr::CStr const &_FileName)
		{
			return _FileName.f_EndsWith(".yaml") || _FileName.f_EndsWith(".yml");
		}
	}

	CSimpleJsonDatabase::CSimpleJsonDatabase(NStr::CStr const &_FileName)
		: mp_FileName(_FileName)
	{
	}

	CSimpleJsonDatabase::~CSimpleJsonDatabase()
	{
		*mp_pWasDeleted = true;
		mp_pChangeSubscriptions->m_Subscriptions.f_Clear();
	}

	NConcurrency::TCUnsafeFuture<void> CSimpleJsonDatabase::f_Destroy() &&
	{
		auto WriteSequencer = fg_Move(mp_WriteSequencer);
		auto Subscriptions = fg_Move(mp_pChangeSubscriptions->m_Subscriptions);

		NConcurrency::TCFutureVector<void> SubscriptionDestroys;
		for (auto &fOnChange : Subscriptions)
			fg_Move(fOnChange).f_Destroy() > SubscriptionDestroys;

		co_await fg_Move(WriteSequencer).f_Destroy().f_Wrap() > NConcurrency::fg_LogError("SimpleJsonDatabase", "Failed to destroy sequencer");
		co_await NConcurrency::fg_AllDone(SubscriptionDestroys).f_Wrap() > NConcurrency::fg_LogError("SimpleJsonDatabase", "Failed to destroy change subscribers");

		co_return {};
	}

	NStr::CStr const &CSimpleJsonDatabase::f_GetFileName() const
	{
		return mp_FileName;
	}

	/// Calls `_fOnChange` when a load finds data that differs from m_Data, and after f_Save writes the file, since callers change
	/// m_Data before saving it. The call runs on the actor `_fOnChange` is bound to, and the load or save waits for it and ignores
	/// its result. Subscribe, load, save and destroy on the actor that owns the database. A callback that uses the database must
	/// run on that actor, and the caller must keep the database alive until the load or save has finished, since a queued call
	/// can start after the database is gone. The subscription can outlive the database, whose destruction drops the subscribers.
	NConcurrency::CActorSubscription CSimpleJsonDatabase::f_OnChange(NConcurrency::TCActorFunctorWeak<NConcurrency::TCFuture<void> ()> &&_fOnChange)
	{
		umint ID = mp_pChangeSubscriptions->m_NextID++;
		mp_pChangeSubscriptions->m_Subscriptions[ID] = fg_Move(_fOnChange);

		// A call queued before the subscription is destroyed can still run afterwards; destroying the functor doesn't wait for it.
		return NConcurrency::g_ActorSubscription / [pChangeSubscriptions = mp_pChangeSubscriptions, ID]() -> NConcurrency::TCFuture<void>
			{
				auto *pOnChange = pChangeSubscriptions->m_Subscriptions.f_FindEqual(ID);
				if (!pOnChange)
					co_return {};

				auto fToDestroy = fg_Move(*pOnChange);
				pChangeSubscriptions->m_Subscriptions.f_Remove(ID);

				co_await fg_Move(fToDestroy).f_Destroy();

				co_return {};
			}
		;
	}

	NConcurrency::TCUnsafeFuture<void> CSimpleJsonDatabase::fp_NotifyChange()
	{
		NConcurrency::TCFutureVector<void> Results;
		for (auto &fOnChange : mp_pChangeSubscriptions->m_Subscriptions)
			fOnChange() > Results;

		co_await NConcurrency::fg_AllDoneWrapped(Results);

		co_return {};
	}

	NConcurrency::TCUnsafeFuture<void> CSimpleJsonDatabase::f_Load()
	{
		auto BlockingActorCheckout = NConcurrency::fg_BlockingActor();
		co_await f_Load(BlockingActorCheckout);

		co_return {};
	}

	// Queues file I/O on the supplied blocking actor, allowing callers to share its checkout across loads.
	NConcurrency::TCUnsafeFuture<void> CSimpleJsonDatabase::f_Load(NConcurrency::CBlockingActorCheckout &_BlockingActorCheckout)
	{
		auto pWasDeleted = mp_pWasDeleted;
		auto Data = co_await
			(
				NConcurrency::g_Dispatch(_BlockingActorCheckout) / [FileName = mp_FileName]() -> CEJsonSortedYaml
				{
					if (!NFile::CFile::fs_FileExists(FileName))
						return CEJsonSortedYaml();

					auto FileData = NFile::CFile::fs_ReadStringFromFile(FileName, true);
					if (fg_IsYamlFile(FileName))
						return CEJsonSortedYaml::fs_FromStringYaml(FileData, FileName, gc_JsonDialectFlags);

					return CEJsonSortedYaml::fs_FromCompatible(CEJsonSortedWithComments::fs_FromStringJsonC(FileData, FileName, gc_JsonDialectFlags));
				}
			)
		;

		if (*pWasDeleted)
			co_return {};

		// Equal data can still differ in comments, which the next save writes back, so the loaded data always replaces m_Data.
		bool bChanged = !(Data == m_Data);
		m_Data = fg_Move(Data);

		if (bChanged)
			co_await fp_NotifyChange();

		co_return {};
	}

	NConcurrency::TCUnsafeFuture<void> CSimpleJsonDatabase::f_Save()
	{
		using namespace NFile;
		using namespace NStr;

		auto pWasDeleted = mp_pWasDeleted;
		{
			auto SequenceSubscription = co_await mp_WriteSequencer.f_Sequence();

			auto BlockingActorCheckout = NConcurrency::fg_BlockingActor();
			co_await
				(
					NConcurrency::g_Dispatch(BlockingActorCheckout) / [FileName = mp_FileName, Data = m_Data]
					{
						CFile::fs_CreateDirectory(CFile::fs_GetPath(FileName));
						EFileAttrib FileAttributes = EFileAttrib_UnixAttributesValid | EFileAttrib_UserRead | EFileAttrib_UserWrite;
						CStr TempFileName = "{}.{}"_f << FileName << NCryptography::fg_FastRandomID();

						CStr FileData;
						if (fg_IsYamlFile(FileName))
							FileData = Data.f_ToStringYaml("  ", gc_JsonDialectFlags);
						else
							FileData = CEJsonSortedWithComments::fs_FromCompatible(Data).f_ToStringJsonC("\t", gc_JsonDialectFlags);

						CFile::fs_WriteStringToFile(TempFileName, FileData, true, FileAttributes);
						CFile::fs_AtomicReplaceFile(TempFileName, FileName);
					}
				)
			;
		}

		if (*pWasDeleted)
			co_return {};

		co_await fp_NotifyChange();

		co_return {};
	}
}
