// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/Yaml>
#include <Mib/Encoding/Json>

using namespace NMib;
using namespace NMib::NEncoding;
using namespace NMib::NStr;

namespace
{
	struct CJsonAssignFromOwned_Tests : public NTest::CTest
	{
		void f_DoTests();
	};

	// A value can be assigned from one of the values inside it, and from itself
	template <typename tf_CJson, typename tf_FToString>
	void fg_TestAssign(tf_CJson const &_Source, tf_FToString const &_fToString)
	{
		tf_CJson const Child = _Source["Child"];
		CStr const Expected = _fToString(Child);

		{
			DMibTestPath("Copy");
			tf_CJson Value = _Source;
			Value = Value["Child"];
			DMibExpect(_fToString(Value), ==, Expected);
		}

		{
			DMibTestPath("Move");
			tf_CJson Value = _Source;
			Value = fg_Move(Value["Child"]);
			DMibExpect(_fToString(Value), ==, Expected);
		}

		{
			DMibTestPath("IntoItself");
			tf_CJson Value = _Source;
			tf_CJson const Copy = _Source;
			Value["Child"] = Value;
			DMibExpect(_fToString(Value["Child"]), ==, _fToString(Copy));
		}

		{
			DMibTestPath("ToItself");
			tf_CJson Value = Child;
			auto &Alias = Value;
			Value = Alias;
			DMibExpect(_fToString(Value), ==, Expected);
		}
	}

	void CJsonAssignFromOwned_Tests::f_DoTests()
	{
		DMibTestSuite("YamlMetadata")
		{
			fg_TestAssign
				(
					CJsonOrderedYaml::fs_FromStringYamlFlow("{Child: !Tag {a: &x 1, b: *x}}")
					, [](CJsonOrderedYaml const &_Value)
					{
						return _Value.f_ToStringYamlFlow();
					}
				)
			;
		};

		// The comments are strings that the source of the test shares, so this suite passes also when they are read after their end. Only a check of the
		// addresses that are read shows that.
		DMibTestSuite("Comments")
		{
			fg_TestAssign
				(
					CJsonOrderedWithComments::fs_FromStringJson5("{\n\t// The comment before the child\n\tChild: {a: 1} // The comment after the child\n}\n")
					, [](CJsonOrderedWithComments const &_Value)
					{
						return _Value.f_ToStringJson5();
					}
				)
			;
		};
	}

	DMibTestRegister(CJsonAssignFromOwned_Tests, Malterlib::Encoding);
}
