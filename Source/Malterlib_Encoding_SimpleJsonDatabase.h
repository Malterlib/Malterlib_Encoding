// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/EJson>
#include <Mib/Concurrency/ConcurrencyDefines>
#include <Mib/Concurrency/ActorSequencerActor>
#include <Mib/Concurrency/ActorSubscription>
#include <Mib/Concurrency/ActorFunctorWeak>

namespace NMib::NEncoding
{
	struct CSimpleJsonDatabase
	{
		CSimpleJsonDatabase(NStr::CStr const &_FileName);
		~CSimpleJsonDatabase();

		NConcurrency::TCUnsafeFuture<void> f_Load();
		NConcurrency::TCUnsafeFuture<void> f_Load(NConcurrency::CBlockingActorCheckout &_BlockingActorCheckout);
		NConcurrency::TCUnsafeFuture<void> f_Save();

		NStr::CStr const &f_GetFileName() const;

		NConcurrency::CActorSubscription f_OnChange(NConcurrency::TCActorFunctorWeak<NConcurrency::TCFuture<void> ()> &&_fOnChange);

		NConcurrency::TCUnsafeFuture<void> f_Destroy() &&;

		CEJsonSortedYaml m_Data;

	private:
		struct CChangeSubscriptions
		{
			NContainer::TCMap<umint, NConcurrency::TCActorFunctorWeak<NConcurrency::TCFuture<void> ()>> m_Subscriptions;
			umint m_NextID = 0;
		};

		NConcurrency::TCUnsafeFuture<void> fp_NotifyChange();

		NStr::CStr mp_FileName;
		NStorage::TCSharedPointer<bool> mp_pWasDeleted = fg_Construct(false);
		NConcurrency::CSequencer mp_WriteSequencer{"JsonDatabaseSequencer"};
		NStorage::TCSharedPointer<CChangeSubscriptions> mp_pChangeSubscriptions = fg_Construct();
	};
}

#ifndef DMibPNoShortCuts
using namespace NMib::NEncoding;
#endif
