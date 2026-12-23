// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include <Mib/Core/Core>

namespace NMib::NEncoding::NTestYaml
{
	// Use a fixed sequence so a failing seed reproduces across platforms.
	struct CRandomSequence
	{
		explicit CRandomSequence(uint64 _Seed);

		uint64 f_Next();
		umint f_Below(umint _nMax);

		uint64 m_State;
	};
}

#include "Test_Malterlib_Encoding_YamlRandom.hpp"
