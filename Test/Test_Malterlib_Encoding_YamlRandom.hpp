// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include "Test_Malterlib_Encoding_YamlRandom.h"

namespace NMib::NEncoding::NTestYaml
{
	inline CRandomSequence::CRandomSequence(uint64 _Seed)
		: m_State(_Seed)
	{
	}

	inline uint64 CRandomSequence::f_Next()
	{
		m_State += constant_uint64(0x9e3779b97f4a7c15);
		uint64 Value = m_State;
		Value = (Value ^ (Value >> 30)) * constant_uint64(0xbf58476d1ce4e5b9);
		Value = (Value ^ (Value >> 27)) * constant_uint64(0x94d049bb133111eb);

		return Value ^ (Value >> 31);
	}

	inline umint CRandomSequence::f_Below(umint _nMax)
	{
		DMibCheck(_nMax > 0);

		return umint(f_Next() % _nMax);
	}
}
