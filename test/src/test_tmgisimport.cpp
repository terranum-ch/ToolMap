/***************************************************************************
 test_tmgisimport.h
 UNIT TESTING for importing gis data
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
#include "../../src/gis/tmgisdatavector.h"
#include "gdal_priv.h"
#include "ogrsf_frmts.h"
#include "../../src/gis/tmimportcsv.h"
#include "../../src/gis/tmimportgis.h"
#include "database_environnement.h"

class TestGISImport : public ::testing::Test {
  protected:
    DataBaseTM* m_db = DatabaseEnvironment::m_db;

    virtual void SetUp() {
        tmGISData::InitGISDrivers(true, true);
        ASSERT_TRUE(m_db->DataBaseOpen(g_TestPathPRJ, g_TestPrj_Fields));
    }
    virtual void TearDown() {
        ;
    }
};

TEST_F(TestGISImport, Open) {
    tmImportGIS myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathSHP, g_TestFileSHP_L)));
    EXPECT_FALSE(myImport.Open(wxFileName(g_TestPathSHP + _T("cantonsuisssssse.shp"))));
    EXPECT_FALSE(myImport.Open(wxFileName(g_TestPathMISC, g_TestFileMisc)));
}

TEST_F(TestGISImport, FileSpatialType) {
    tmImportGIS myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathSHP + g_TestFileSHP_PLG)));
    EXPECT_EQ(myImport.GetGeometryType(), LAYER_SPATIAL_POLYGON);
}

TEST_F(TestGISImport, FeatureCount) {
    tmImportGIS myImport;
    EXPECT_TRUE(myImport.GetFeatureCount() == wxNOT_FOUND);
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathSHP + g_TestFileSHP_PLG)));
    EXPECT_EQ(myImport.GetFeatureCount(), 26);
}

TEST_F(TestGISImport, ImportInto) {
    tmImportGIS myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathSHP + g_TestFileSHP_PLG)));
    EXPECT_FALSE(myImport.Import(m_db, nullptr, nullptr));
    myImport.SetTarget(TOC_NAME_LINES);
    EXPECT_TRUE(myImport.Import(m_db, nullptr, nullptr));
}

// a shapefile containing "null shape" records (features without geometry)
TEST_F(TestGISImport, ImportShapefileWithNullShapes) {
    wxFileName myFileName(g_TestPathEXPORT, _T("import_null_shapes.shp"));
    const wxCharBuffer myPath = myFileName.GetFullPath().mb_str(wxConvUTF8);
    GDALDriver* myDriver = GetGDALDriverManager()->GetDriverByName("ESRI Shapefile");
    ASSERT_NE(myDriver, nullptr);
    if (myFileName.Exists()) {
        myDriver->Delete(myPath);
    }

    GDALDataset* myDataset = myDriver->Create(myPath, 0, 0, 0, GDT_Unknown, nullptr);
    ASSERT_NE(myDataset, nullptr);
    OGRLayer* myLayer = myDataset->CreateLayer("import_null_shapes", nullptr, wkbLineString, nullptr);
    ASSERT_NE(myLayer, nullptr);
    OGRFieldDefn myField("ID", OFTInteger);
    ASSERT_EQ(myLayer->CreateField(&myField), OGRERR_NONE);

    const char* myWkts[] = {"LINESTRING (0 0,10 10)", nullptr, "LINESTRING (10 10,20 0)", nullptr};
    for (int i = 0; i < 4; i++) {
        OGRFeature* myFeature = OGRFeature::CreateFeature(myLayer->GetLayerDefn());
        myFeature->SetField("ID", i);
        if (myWkts[i] != nullptr) {
            OGRGeometry* myGeom = nullptr;
            ASSERT_EQ(OGRGeometryFactory::createFromWkt(myWkts[i], nullptr, &myGeom), OGRERR_NONE);
            myFeature->SetGeometryDirectly(myGeom);
        }
        ASSERT_EQ(myLayer->CreateFeature(myFeature), OGRERR_NONE);
        OGRFeature::DestroyFeature(myFeature);
    }
    GDALClose(myDataset);

    tmImportGIS myImport;
    ASSERT_TRUE(myImport.Open(myFileName));
    EXPECT_EQ(myImport.GetFeatureCount(), 4);
    myImport.SetTarget(TOC_NAME_LINES);
    EXPECT_TRUE(myImport.Import(m_db, nullptr, nullptr));

    myDriver->Delete(myPath);
}

// importing CSV
TEST_F(TestGISImport, OpenCSV) {
    tmImportCSV myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathMISC, g_TestFileCSV)));
}

TEST_F(TestGISImport, GettingColumns) {
    tmImportCSV myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathMISC, g_TestFileCSV)));
    wxArrayString myCols = myImport.GetFieldsList();
    EXPECT_TRUE(myCols.GetCount() > 0);
    for (unsigned int i = 0; i < myCols.GetCount(); i++) {
        wxLogMessage(_T("Column %d - '%s'"), i, myCols.Item(i).c_str());
    }
}

TEST_F(TestGISImport, ImportCSV) {
    tmImportCSV myImport;
    EXPECT_TRUE(myImport.Open(wxFileName(g_TestPathMISC, g_TestFileCSV)));
    myImport.SetXYColumn(0, 2);
    myImport.SetTarget(TOC_NAME_POINTS);
    EXPECT_TRUE(myImport.Import(m_db, nullptr, nullptr));
}
