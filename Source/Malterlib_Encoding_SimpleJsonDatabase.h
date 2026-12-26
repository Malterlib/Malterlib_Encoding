// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/EJson>
#include <Mib/Concurrency/ConcurrencyDefines>
#include <Mib/Concurrency/ActorSequencerActor>

namespace NMib::NEncoding
{
	struct CSimpleJsonDatabase
	{
		CSimpleJsonDatabase(NStr::CStr const &_FileName);
		~CSimpleJsonDatabase();

		NConcurrency::TCUnsafeFuture<void> f_Load();
		NConcurrency::TCUnsafeFuture<void> f_Load(NConcurrency::CBlockingActorCheckout &_BlockingActorCheckout);
		NConcurrency::TCUnsafeFuture<void> f_Save();

		DMibReturnsPart() NStr::CStr const &f_GetFileName() const;

		NConcurrency::TCUnsafeFuture<void> f_Destroy() &&;

		CEJsonSortedYaml m_Data;

	private:
		NStr::CStr mp_FileName;
		NStorage::TCSharedPointer<bool> mp_pWasDeleted = fg_Construct(false);
		NConcurrency::CSequencer mp_WriteSequencer{"JsonDatabaseSequencer"};
	};
}

#ifndef DMibPNoShortCuts
using namespace NMib::NEncoding;
#endif
