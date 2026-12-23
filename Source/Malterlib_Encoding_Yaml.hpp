// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include "Malterlib_Encoding_Yaml.h"
#include "Malterlib_Encoding_Json_Parse.h"
#include "Malterlib_Encoding_Json_Generate.h"
#include "Malterlib_Encoding_EJson.h"
#include <Mib/Encoding/Base64>

#include "Malterlib_Encoding_Yaml_ParseNode.h"
#include "Malterlib_Encoding_Yaml_Common.hpp"
#include "Malterlib_Encoding_Yaml_UserType.hpp"
#include "Malterlib_Encoding_Yaml_ParseScalar.hpp"
#include "Malterlib_Encoding_Yaml_ParseNode.hpp"
#include "Malterlib_Encoding_Yaml_ParseBlock.hpp"
#include "Malterlib_Encoding_Yaml_ParseFlow.hpp"
#include "Malterlib_Encoding_Yaml_GenerateFlow.hpp"
#include "Malterlib_Encoding_Yaml_GenerateBlock.hpp"
#include "Malterlib_Encoding_Yaml_Timestamp.hpp"
#include "Malterlib_Encoding_Yaml_View.hpp"

namespace NMib::NEncoding
{
	template <typename t_CParent>
	template <typename tf_CParseContext>
	auto TCJsonValue<t_CParent>::fs_FromStringYaml(NStr::CStr const &_String, NStr::CStr const &_FileName, EJsonDialectFlag _Flags) -> CValue
	{
		using CMetadataString = TCConditional<CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata, NStr::CStr, CEmpty>;

		static_assert
			(
				!tf_CParseContext::mc_bRecordYamlMetadata || CValue::mc_bPreserveYamlMetadata
				, "recording YAML metadata requires a YAML-metadata-preserving alias (e.g. CJsonOrderedYaml)"
			)
		;

		NYaml::fg_AssertExclusiveRecording<tf_CParseContext>();

		CValue Output;
		NStr::CStr ToParse = _String;
		uch8 const *pParse = reinterpret_cast<uch8 const *>(ToParse.f_GetStr());
		uch8 const *pEnd = pParse + ToParse.f_GetLen();

		tf_CParseContext Context;
		Context.m_pStartParse = pParse;
		Context.m_FileName = _FileName;
		Context.m_Flags = _Flags;
		Context.m_pEnd = pEnd;
		NYaml::fg_FindNextYamlUnprintable(Context, pParse);

		// Nested aliases can expand exponentially. Cap the allowance even for large inputs so padding cannot raise it indefinitely.
		Context.m_nMaxAliasNodes = umint
			(
				fg_Clamp
				(
					uint64(ToParse.f_GetLen()) * tf_CParseContext::mc_nMaxAliasNodesPerByte
					, uint64(tf_CParseContext::mc_nMaxAliasNodesSmall)
					, uint64(tf_CParseContext::mc_nMaxAliasNodesLarge)
				)
			)
		;

		CMetadataString LeadingComment;
		NYaml::fg_SkipYamlDocumentPrefix(pParse, Context, LeadingComment);
		NYaml::fg_EnsureYamlTagHandles(Context);
		NYaml::fg_ParseYamlDirectives(pParse, Context, LeadingComment);

		if (NYaml::fg_AtYamlLineStart(pParse, Context.m_pStartParse) && NYaml::fg_IsYamlDocumentMarker(pParse, '-'))
		{
			pParse += 3;
			NYaml::fg_SkipYamlSeparation<false>(pParse, Context, LeadingComment);
		}

		NYaml::TCYamlAnchors<CValue> Anchors;
		NYaml::fg_ParseYamlValueWithHooks
			(
				Output
				, pParse
				, Context
				, [&]
				{
					NYaml::fg_ParseYamlRootNode(Output, pParse, Context, Anchors);
				}
			)
		;

		CMetadataString TrailingComment;
		NYaml::fg_SkipYamlSeparation<false>(pParse, Context, TrailingComment);

		auto fAtMarker = [&](uch8 _MarkerCharacter)
			{
				return NYaml::fg_AtYamlLineStart(pParse, Context.m_pStartParse) && NYaml::fg_IsYamlDocumentMarker(pParse, _MarkerCharacter);
			}
		;

		bool bEnded = fAtMarker('.');
		if (bEnded)
			NYaml::fg_SkipYamlDocumentPrefix(pParse, Context, TrailingComment);

		// A trailing % can be indented, so it need not start a directive.
		if (fAtMarker('-') || (bEnded && *pParse == '%'))
			NYaml::fg_ThrowYamlParseError(Context, "Expected end of input after one YAML document", pParse);

		if constexpr (CValue::mc_bPreserveYamlMetadata && tf_CParseContext::mc_bRecordYamlMetadata)
		{
			if (!LeadingComment.f_IsEmpty())
				Output.f_Yaml().f_SetLeadingComment(LeadingComment + Output.f_Yaml().f_LeadingComment());

			if (!TrailingComment.f_IsEmpty())
				Output.f_Yaml().f_SetTrailingComment(fg_Move(TrailingComment));

			Output.f_Yaml().f_SetDocumentTagHandles(fg_Move(Context.m_DocumentTagHandles));
		}

		// Check only through the current byte. Later bytes may belong to a quoted scalar the parser never reached.
		NYaml::fg_CheckYamlUnprintable(Context, pParse + 1);

		if (*pParse)
			NYaml::fg_ThrowYamlParseError(Context, "Unexpected character after YAML document", pParse);

		return fg_Move(Output);
	}

	template <typename t_CParent>
	auto TCJsonValue<t_CParent>::fs_FromStringYaml(NStr::CStr const &_String, NStr::CStr const &_FileName, EJsonDialectFlag _Flags) -> CValue
	{
		if constexpr (CValue::mc_bPreserveYamlMetadata)
			return fs_FromStringYaml<NYaml::CRecordingParseContext>(_String, _FileName, _Flags);
		else
			return fs_FromStringYaml<NYaml::CParseContext>(_String, _FileName, _Flags);
	}

	template <typename t_CParent>
	auto TCJsonValue<t_CParent>::fs_FromStringYamlBlock(NStr::CStr const &_String, NStr::CStr const &_FileName, EJsonDialectFlag _Flags) -> CValue
	{
		if constexpr (CValue::mc_bPreserveYamlMetadata)
			return fs_FromStringYaml<NYaml::CBlockOnlyRecordingParseContext>(_String, _FileName, _Flags);
		else
			return fs_FromStringYaml<NYaml::CBlockOnlyParseContext>(_String, _FileName, _Flags);
	}

	template <typename t_CParent>
	auto TCJsonValue<t_CParent>::fs_FromStringYamlFlow(NStr::CStr const &_String, NStr::CStr const &_FileName, EJsonDialectFlag _Flags) -> CValue
	{
		if constexpr (CValue::mc_bPreserveYamlMetadata)
			return fs_FromStringYaml<NYaml::CFlowOnlyRecordingParseContext>(_String, _FileName, _Flags);
		else
			return fs_FromStringYaml<NYaml::CFlowOnlyParseContext>(_String, _FileName, _Flags);
	}

	template <typename t_CParent>
	template <typename tf_CParseContext>
	NStr::CStr TCJsonValue<t_CParent>::f_ToStringYamlContext(ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags) const
	{
		NStr::CStr Return;
		{
			NStr::CStr::CAppender Appender(Return);
			NYaml::fg_GenerateYamlDocument<tf_CParseContext>(Appender, static_cast<CValue const &>(*this), _pPrettySeparator, _Flags);
		}
		return Return;
	}

	template <typename t_CParent>
	NStr::CStr TCJsonValue<t_CParent>::f_ToStringYaml(ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags) const
	{
		return f_ToStringYamlContext<NYaml::CParseContext>(_pPrettySeparator, _Flags);
	}

	template <typename t_CParent>
	NStr::CStr TCJsonValue<t_CParent>::f_ToStringYamlFlow(ch8 const *_pPrettySeparator, EJsonDialectFlag _Flags) const
	{
		return f_ToStringYamlContext<NYaml::CFlowOnlyParseContext>(_pPrettySeparator, _Flags);
	}
}

#include "Malterlib_Encoding_Yaml_GenerateColored.hpp"
