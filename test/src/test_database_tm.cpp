/***************************************************************************
 test_database_tm.h
 Testing Database TM class
 -------------------
 copyright : (C) 2009 CREALP Lucien Schreiber
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "gtest/gtest.h"

#include "test_param.h"
#include "database_environnement.h"

class TestDatabaseTM : public ::testing::Test {
  protected:
    DataBaseTM* m_db = DatabaseEnvironment::m_db;

    virtual void SetUp() {
        ;
    }
    virtual void TearDown() {
        ;
    }
};

TEST_F(TestDatabaseTM, TableExist) {
    EXPECT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));
    EXPECT_TRUE(m_db->TableExist(_T("generic_lines")));
    EXPECT_FALSE(m_db->TableExist(_T("generic_linesss")));
    EXPECT_TRUE(m_db->TableExist(_T("dmn_layer_object")));
    EXPECT_TRUE(m_db->TableExist(_T("prj_settings")));
}

TEST_F(TestDatabaseTM, ToolMapVersion) {
    EXPECT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));
    EXPECT_EQ(m_db->GetDatabaseToolMapVersion(), TM_DATABASE_VERSION);
}

TEST_F(TestDatabaseTM, CreateNewTMDatabase) {
    // EXPECT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));
    //  deleting if existing
    if (m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit13)) {
        wxLogDebug(wxT("Deleting database : %s"), m_db->DataBaseGetName().c_str());
        EXPECT_TRUE(m_db->DataBaseDelete());
    }

    PrjDefMemManage myPrjdef;
    myPrjdef.m_PrjName = g_TestPrj_Edit;
    myPrjdef.m_PrjPath = g_TestPathPRJ;
    myPrjdef.m_PrjProjType = PROJ_SWISS_CH1903;
    myPrjdef.m_PrjUnitType = UNIT_METERS;

    EXPECT_FALSE(m_db->CreateTMDatabase(&myPrjdef));
    myPrjdef.m_PrjName = g_TestPrj_Edit13;
    EXPECT_TRUE(m_db->CreateTMDatabase(&myPrjdef));
    EXPECT_EQ(m_db->OpenTMDatabase(myPrjdef.m_PrjPath + wxFileName::GetPathSeparator() + myPrjdef.m_PrjName),
              tmDB_OPEN_OK);
}

TEST_F(TestDatabaseTM, OpenTMDatabase) {
    EXPECT_EQ(m_db->OpenTMDatabase(g_TestPathPRJ + g_TestPrj_Edit), tmDB_OPEN_OK);
    EXPECT_TRUE(m_db->OpenTMDatabase(g_TestPathPRJ + g_TestPrj_MyTest) >= tmDB_OPEN_FAILED_NOT_TM_DB);
    int myStatus = m_db->OpenTMDatabase(g_TestPathPRJ + g_TestPrj_LuganoTM);
    EXPECT_LE(tmDB_OPEN_FAILED_WRONG_VERSION, myStatus);
    wxLogError(_("%s is wrong version %d"), g_TestPrj_LuganoTM.c_str(), myStatus);
    EXPECT_TRUE(m_db->GetDatabaseToolMapVersion() != TM_DATABASE_VERSION);
}

TEST_F(TestDatabaseTM, ConvertPath) {
    EXPECT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));
    wxString myPath = _T("C:\\Test\\");
    wxString myUnixPath = _T("User/share/test");
    wxString myConvertedPath = _T("C:\\\\Test\\\\");
#ifdef __WINDOWS__
    EXPECT_TRUE(DataBaseTM::ConvertPath(myPath));
    EXPECT_TRUE(DataBaseTM::ConvertPath(myUnixPath));
#else
    EXPECT_FALSE(DataBaseTM::ConvertPath(myPath));
    EXPECT_FALSE(DataBaseTM::ConvertPath(myUnixPath));
#endif
}

// query names and code are free text typed by the user
TEST_F(TestDatabaseTM, EditQueriesWithSpecialCharacters) {
    ASSERT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));

    const wxString myName = _T("O'Brien \"test\" C:\\data\\");
    const wxString myCode = _T("SELECT OBJECT_ID FROM generic_lines WHERE OBJECT_ID > 0 -- it's \"quoted\" \\");
    ASSERT_TRUE(m_db->EditQueries(0, myName, myCode));
    long myQid = m_db->DataBaseGetLastInsertedID();
    ASSERT_NE(myQid, wxNOT_FOUND);

    int myTarget = -1;
    wxString myReadName;
    wxString myReadCode;
    EXPECT_TRUE(m_db->GetQueriesById(myQid, myTarget, myReadName, myReadCode));
    EXPECT_EQ(myReadName, myName);
    EXPECT_EQ(myReadCode, myCode);
    EXPECT_EQ(myTarget, 0);

    // update path
    const wxString myName2 = myName + _T("'); DROP TABLE prj_settings; -- ");
    EXPECT_TRUE(m_db->EditQueries(0, myName2, myCode, myQid));
    EXPECT_TRUE(m_db->GetQueriesById(myQid, myTarget, myReadName, myReadCode));
    EXPECT_EQ(myReadName, myName2);
    EXPECT_TRUE(m_db->TableExist(_T("prj_settings")));

    EXPECT_TRUE(m_db->DeleteQuery(myQid));
}

// paths come from the file system and may contain quotes or backslashes
TEST_F(TestDatabaseTM, ProjectPathsWithSpecialCharacters) {
    ASSERT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Edit));

    wxString myOriginalBackup;
    wxString myOriginalExport;
    int myOriginalExportType = 0;
    m_db->GetProjectBackupPath(myOriginalBackup);
    m_db->GetProjectExportData(myOriginalExportType, myOriginalExport);

    const wxString myPath = wxString(_T("C:\\temp\\new \"folder\"\\O'Brien\\")) + _T("\"; DROP TABLE prj_settings; -- ");
    wxString myRead;
    EXPECT_TRUE(m_db->SetProjectBackupPath(myPath));
    m_db->GetProjectBackupPath(myRead);
    EXPECT_EQ(myRead, myPath);

    int myExportType = -1;
    EXPECT_TRUE(m_db->SetProjectExportData(1, myPath));
    m_db->GetProjectExportData(myExportType, myRead);
    EXPECT_EQ(myRead, myPath);
    EXPECT_EQ(myExportType, 1);
    EXPECT_TRUE(m_db->TableExist(_T("prj_settings")));

    // restore
    EXPECT_TRUE(m_db->SetProjectBackupPath(myOriginalBackup));
    EXPECT_TRUE(m_db->SetProjectExportData(myOriginalExportType, myOriginalExport));
    m_db->GetProjectBackupPath(myRead);
    EXPECT_EQ(myRead, myOriginalBackup);
}
