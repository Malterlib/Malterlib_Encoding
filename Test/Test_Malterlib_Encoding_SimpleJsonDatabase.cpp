// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Encoding/SimpleJsonDatabase>
#include <Mib/Encoding/Yaml>
#include <Mib/Concurrency/ConcurrencyManager>
#include <Mib/File/File>
#include <Mib/Test/Exception>

namespace
{
	using namespace NMib;
	using namespace NMib::NConcurrency;
	using namespace NMib::NEncoding;

	struct CSimpleJsonDatabase_Tests : public NTest::CTest
	{
		void f_DoTests();
	};

	void CSimpleJsonDatabase_Tests::f_DoTests()
	{
		DMibTestSuite("JsonC") -> TCFuture<void>
		{
			NStr::CStr FilePath = NFile::CFile::fs_GetProgramDirectory() + "/TestSimpleJsonDatabase.json";
			fg_TestAddCleanupPath(FilePath);

			NFile::CFile::fs_WriteStringToFile
				(
					FilePath
					, "// header\n"
					"{\n"
					"\t// keep me\n"
					"\t\"Alpha\": 1, // inline\n"
					"\t\"Beta\": 2\n"
					"}\n"
				)
			;

			CSimpleJsonDatabase Database(FilePath);
			co_await Database.f_Load();

			DMibExpect(Database.m_Data["Alpha"].f_Integer(), ==, 1);
			DMibExpect(Database.m_Data["Beta"].f_Integer(), ==, 2);
			DMibExpect(Database.m_Data.f_Yaml().f_LeadingComment(), ==, "# header\n");
			DMibExpect(Database.m_Data["Alpha"].f_Yaml().f_LineComment(), ==, " # inline");

			Database.m_Data["Beta"] = 3;
			Database.m_Data["Gamma"] = true;
			Database.m_Data["Delta"] = fp64(0.1) + fp64(0.2);
			Database.m_Data["Undefined"] = CEJsonSortedYaml();
			co_await Database.f_Save();

			auto SavedText = NFile::CFile::fs_ReadStringFromFile(FilePath, true);
			DMibExpect(SavedText.f_Find("// header"), >=, 0);
			DMibExpect(SavedText.f_Find("// keep me"), >=, 0);
			DMibExpect(SavedText.f_Find("// inline"), >=, 0);
			DMibExpect(SavedText.f_Find("\"Beta\": 3"), >=, 0);
			DMibExpect(SavedText.f_Find("\"Gamma\": true"), >=, 0);

			CSimpleJsonDatabase Reloaded(FilePath);
			co_await Reloaded.f_Load();
			DMibExpect(Reloaded.m_Data["Beta"].f_Integer(), ==, 3);
			DMibExpect(Reloaded.m_Data["Gamma"].f_Boolean(), ==, true);
			DMibExpect(Reloaded.m_Data["Delta"].f_Float(), ==, fp64(0.1) + fp64(0.2));
			DMibExpect(Reloaded.m_Data.f_GetMember("Undefined") != nullptr, ==, true);
			DMibExpect(Reloaded.m_Data["Undefined"].f_IsValid(), ==, false);
			DMibExpect(Reloaded.m_Data["Alpha"].f_Yaml().f_LineComment(), ==, " # inline");

			co_await fg_Move(Reloaded).f_Destroy();
			co_await fg_Move(Database).f_Destroy();

			co_return {};
		};

		DMibTestSuite("Yaml") -> TCFuture<void>
		{
			NStr::CStr FilePath = NFile::CFile::fs_GetProgramDirectory() + "/TestSimpleJsonDatabase.yaml";
			fg_TestAddCleanupPath(FilePath);

			NFile::CFile::fs_WriteStringToFile
				(
					FilePath
					, "# header\n"
					"Alpha: 1 # inline\n"
					"Beta: 2\n"
				)
			;

			CSimpleJsonDatabase Database(FilePath);
			co_await Database.f_Load();

			DMibExpect(Database.m_Data["Alpha"].f_Integer(), ==, 1);
			DMibExpect(Database.m_Data["Beta"].f_Integer(), ==, 2);
			DMibExpect(Database.m_Data["Alpha"].f_Yaml().f_LineComment(), ==, " # inline");

			Database.m_Data["Beta"] = 3;
			Database.m_Data["Gamma"] = true;
			Database.m_Data["Delta"] = fp64(0.1) + fp64(0.2);
			Database.m_Data["Undefined"] = CEJsonSortedYaml();
			co_await Database.f_Save();

			auto SavedText = NFile::CFile::fs_ReadStringFromFile(FilePath, true);
			DMibExpect(SavedText.f_Find("# header"), >=, 0);
			DMibExpect(SavedText.f_Find("Alpha: 1 # inline"), >=, 0);
			DMibExpect(SavedText.f_Find("Beta: 3"), >=, 0);
			DMibExpect(SavedText.f_Find("Gamma: true"), >=, 0);

			CSimpleJsonDatabase Reloaded(FilePath);
			co_await Reloaded.f_Load();
			DMibExpect(Reloaded.m_Data["Beta"].f_Integer(), ==, 3);
			DMibExpect(Reloaded.m_Data["Gamma"].f_Boolean(), ==, true);
			DMibExpect(Reloaded.m_Data["Delta"].f_Float(), ==, fp64(0.1) + fp64(0.2));
			DMibExpect(Reloaded.m_Data.f_GetMember("Undefined") != nullptr, ==, true);
			DMibExpect(Reloaded.m_Data["Undefined"].f_IsValid(), ==, false);

			co_await fg_Move(Reloaded).f_Destroy();
			co_await fg_Move(Database).f_Destroy();

			co_return {};
		};

		DMibTestSuite("OnChange") -> TCFuture<void>
		{
			NStr::CStr FilePath = NFile::CFile::fs_GetProgramDirectory() + "/TestSimpleJsonDatabaseOnChange.json";
			fg_TestAddCleanupPath(FilePath);

			NFile::CFile::fs_WriteStringToFile(FilePath, "{\"Alpha\": 1}\n");

			CSimpleJsonDatabase Database(FilePath);
			NStorage::TCSharedPointer<umint> pChanges = fg_Construct(umint(0));
			CActorSubscription Subscription = Database.f_OnChange
				(
					g_ActorFunctorWeak / [pChanges]() -> TCFuture<void>
					{
						++*pChanges;

						co_return {};
					}
				)
			;

			co_await Database.f_Load();
			DMibExpect(*pChanges, ==, 1);

			{
				DMibTestPath("Unchanged file");
				co_await Database.f_Load();
				DMibExpect(*pChanges, ==, 1);
			}

			{
				DMibTestPath("Changed file");
				NFile::CFile::fs_WriteStringToFile(FilePath, "{\n\t\"Alpha\": 2 // first\n}\n");
				co_await Database.f_Load();
				DMibExpect(*pChanges, ==, 2);
				DMibExpect(Database.m_Data["Alpha"].f_Integer(), ==, 2);
			}

			{
				DMibTestPath("Comment edit");
				NFile::CFile::fs_WriteStringToFile(FilePath, "{\n\t\"Alpha\": 2 // second\n}\n");
				co_await Database.f_Load();
				DMibExpect(*pChanges, ==, 2);
				DMibExpect(Database.m_Data["Alpha"].f_Yaml().f_LineComment(), ==, " # second");
			}

			{
				DMibTestPath("Save");
				Database.m_Data["Alpha"] = 3;
				co_await Database.f_Save();
				DMibExpect(*pChanges, ==, 3);
			}

			{
				DMibTestPath("Unsubscribed");
				co_await Subscription->f_Destroy();
				NFile::CFile::fs_WriteStringToFile(FilePath, "{\"Alpha\": 4}\n");
				co_await Database.f_Load();
				DMibExpect(*pChanges, ==, 3);
			}

			{
				DMibTestPath("Subscription outlives database");
				CActorSubscription LateSubscription;
				{
					CSimpleJsonDatabase LateDatabase(FilePath);
					LateSubscription = LateDatabase.f_OnChange
						(
							g_ActorFunctorWeak / [pChanges]() -> TCFuture<void>
							{
								++*pChanges;

								co_return {};
							}
						)
					;

					co_await fg_Move(LateDatabase).f_Destroy();
				}

				co_await LateSubscription->f_Destroy();
				DMibExpect(*pChanges, ==, 3);
			}

			co_await fg_Move(Database).f_Destroy();

			co_return {};
		};
	}

	DMibTestRegister(CSimpleJsonDatabase_Tests, Malterlib::Encoding);
}
