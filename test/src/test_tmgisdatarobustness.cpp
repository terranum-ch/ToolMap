/***************************************************************************
 test_tmgisdatarobustness.cpp
 UNIT TESTING for reading unusual GIS / text data without crashing:
 null shapes, degenerate parts, unsupported geometry types, palette
 rasters with out of range values and text files with short lines.
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include <wx/file.h>

#include <vector>

#include "../../src/core/textparser.h"
#include "../../src/core/tmsnappingmemory.h"
#include "../../src/gis/tmgisdatarastertiff.h"
#include "../../src/gis/tmgisdatavectorshp.h"
#include "gtest/gtest.h"
#include "test_param.h"

namespace {

// safety net: a reader that never reports the end of the layer would loop forever
const int kMaxIterations = 100;

OGRGeometry* FromWkt(const char* wkt) {
    OGRGeometry* geom = nullptr;
    EXPECT_EQ(OGRGeometryFactory::createFromWkt(wkt, nullptr, &geom), OGRERR_NONE) << wkt;
    return geom;
}

// Adds a feature to the layer. A null geometry creates a feature without geometry,
// like a "null shape" record of a shapefile. Takes ownership of the geometry.
void AddFeature(OGRLayer* layer, OGRGeometry* geom) {
    ASSERT_NE(layer, nullptr);
    OGRFeature* feature = OGRFeature::CreateFeature(layer->GetLayerDefn());
    if (geom != nullptr) {
        feature->SetGeometryDirectly(geom);
    }
    EXPECT_EQ(layer->CreateFeature(feature), OGRERR_NONE);
    OGRFeature::DestroyFeature(feature);
}

OGRLineString* SinglePointLine(double x, double y) {
    auto* line = new OGRLineString();
    line->addPoint(x, y);
    return line;
}

}  // namespace

class TestGISDataRobustness : public ::testing::Test {
  protected:
    virtual void SetUp() {
        tmGISData::InitGISDrivers(true, true);
    }
};

TEST_F(TestGISDataRobustness, EmptyNamesAreRejected) {
    tmGISDataVectorSHP shp;
    EXPECT_FALSE(shp.Open(wxEmptyString));

    tmGISDataRasterTIFF raster;
    EXPECT_FALSE(raster.Open(wxEmptyString));
}

// file, layer and field names are converted to UTF-8 for GDAL
TEST_F(TestGISDataRobustness, ShapefileWithNonAsciiName) {
    wxFileName myFile(wxFileName::GetTempDir(), wxString::FromUTF8("tm_r\xC3\xA9sum\xC3\xA9_\xE5\x9C\xB0\xE5\x9B\xBE"),
                      _T("shp"));
    const wxString myExtensions[] = {_T("shp"), _T("shx"), _T("dbf"), _T("prj"), _T("cpg")};
    auto removeFiles = [&]() {
        for (const auto& ext : myExtensions) {
            wxFileName f(myFile);
            f.SetExt(ext);
            if (f.FileExists()) wxRemoveFile(f.GetFullPath());
        }
    };
    removeFiles();

    {
        tmGISDataVectorSHP shp;
        ASSERT_TRUE(shp.CreateFile(myFile, 1));
        EXPECT_TRUE(shp.AddFieldText(_T("NAME"), 20));
        EXPECT_TRUE(shp.AddFieldNumeric(_T("VALUE"), true));
        EXPECT_TRUE(shp.AddFieldDate(_T("DATE")));
        EXPECT_FALSE(shp.AddFieldText(wxEmptyString, 20));
        EXPECT_FALSE(shp.AddFieldNumeric(wxEmptyString, false));
        EXPECT_FALSE(shp.AddFieldDate(wxEmptyString));
    }

    {
        tmGISDataVectorSHP shp;
        ASSERT_TRUE(shp.Open(myFile.GetFullPath()));
        wxArrayString myFields;
        EXPECT_TRUE(shp.GetFieldsName(myFields));
        ASSERT_EQ(myFields.GetCount(), 3);
        EXPECT_EQ(myFields[0], _T("NAME"));
        EXPECT_EQ(myFields[1], _T("VALUE"));
        EXPECT_EQ(myFields[2], _T("DATE"));
    }
    removeFiles();
}

TEST_F(TestGISDataRobustness, LineReaderSkipsNullAndDegenerateGeometries) {
    tmGISDataVectorSHPMemory shp;
    ASSERT_TRUE(shp.CreateFile(wxFileName("robustness_lines"), 0));
    OGRLayer* layer = shp.GetLayerRef();

    AddFeature(layer, FromWkt("LINESTRING (0 0,1 1,2 2)"));
    AddFeature(layer, nullptr);  // null shape
    // multi-line whose middle part has a single vertex
    auto* multi = new OGRMultiLineString();
    multi->addGeometryDirectly(FromWkt("LINESTRING (0 0,1 1)"));
    multi->addGeometryDirectly(SinglePointLine(2, 2));
    multi->addGeometryDirectly(FromWkt("LINESTRING (3 3,4 4)"));
    AddFeature(layer, multi);
    AddFeature(layer, SinglePointLine(5, 5));       // degenerate line
    AddFeature(layer, FromWkt("POINT (1 1)"));      // not a line
    AddFeature(layer, FromWkt("LINESTRING (6 6,7 7)"));

    shp.ResetReading();
    std::vector<int> vertexCounts;
    int skipped = 0;
    bool isOver = false;
    int iterations = 0;
    while (iterations++ < kMaxIterations) {
        int nbVertex = -1;
        long oid = 0;
        wxRealPoint* pts = shp.GetNextDataLine(nbVertex, oid, isOver);
        if (isOver) {
            EXPECT_EQ(pts, nullptr);
            break;
        }
        if (pts == nullptr) {
            EXPECT_EQ(nbVertex, 0);
            skipped++;
            continue;
        }
        vertexCounts.push_back(nbVertex);
        delete[] pts;
    }

    EXPECT_TRUE(isOver) << "line reader never reached the end of the layer";
    EXPECT_EQ(vertexCounts, (std::vector<int>{3, 2, 2, 2}));
    EXPECT_EQ(skipped, 4);  // null shape, 1-vertex part, 1-vertex line, point
}

TEST_F(TestGISDataRobustness, PointReaderSkipsNullAndEmptyGeometries) {
    tmGISDataVectorSHPMemory shp;
    ASSERT_TRUE(shp.CreateFile(wxFileName("robustness_points"), 1));
    OGRLayer* layer = shp.GetLayerRef();

    AddFeature(layer, FromWkt("POINT (1 1)"));
    AddFeature(layer, nullptr);  // null shape
    AddFeature(layer, FromWkt("MULTIPOINT ((2 2),(3 3))"));
    AddFeature(layer, new OGRMultiPoint());                 // empty multi-point
    AddFeature(layer, FromWkt("LINESTRING (0 0,1 1)"));     // not a point
    AddFeature(layer, FromWkt("POINT (4 4)"));

    shp.ResetReading();
    std::vector<double> xs;
    int skipped = 0;
    bool isOver = false;
    int iterations = 0;
    while (iterations++ < kMaxIterations) {
        long oid = 0;
        wxRealPoint* pt = shp.GetNextDataPoint(oid, isOver);
        if (isOver) {
            break;
        }
        if (pt == nullptr) {
            skipped++;
            continue;
        }
        xs.push_back(pt->x);
        delete pt;
    }

    EXPECT_TRUE(isOver) << "point reader never reached the end of the layer";
    EXPECT_EQ(xs, (std::vector<double>{1, 2, 3, 4}));
    EXPECT_EQ(skipped, 3);
}

TEST_F(TestGISDataRobustness, PolygonReaderSkipsUnsupportedFeatures) {
    tmGISDataVectorSHPMemory shp;
    ASSERT_TRUE(shp.CreateFile(wxFileName("robustness_polygons"), 2));
    OGRLayer* layer = shp.GetLayerRef();

    AddFeature(layer, FromWkt("POLYGON ((0 0,10 0,10 10,0 10,0 0),(2 2,4 2,4 4,2 2))"));
    AddFeature(layer, nullptr);                                         // null shape
    AddFeature(layer, FromWkt("MULTIPOLYGON (((0 0,1 0,1 1,0 0)))"));  // unsupported
    AddFeature(layer, FromWkt("POINT (1 1)"));                          // not a polygon
    // polygon with a degenerate (single vertex) interior ring
    auto* poly = new OGRPolygon();
    auto* exterior = new OGRLinearRing();
    exterior->addPoint(20, 20);
    exterior->addPoint(30, 20);
    exterior->addPoint(30, 30);
    exterior->addPoint(20, 20);
    auto* hole = new OGRLinearRing();
    hole->addPoint(25, 25);
    poly->addRingDirectly(exterior);
    poly->addRingDirectly(hole);
    AddFeature(layer, poly);

    // first pass: read everything, the way tmDrawer does
    shp.ResetReading();
    std::vector<int> ringCounts;
    int validRings = 0;
    int invalidRings = 0;
    int iterations = 0;
    long oid = 0;
    int nbRings = 0;
    while ((nbRings = shp.GetNextDataPolygonInfo(oid)) > 0 && iterations++ < kMaxIterations) {
        ringCounts.push_back(nbRings);
        for (int ring = 0; ring < nbRings; ring++) {
            int nbVertex = -1;
            wxRealPoint* pts = shp.GetNextDataPolygon(ring, nbVertex);
            if (pts == nullptr) {
                EXPECT_EQ(nbVertex, 0);
                invalidRings++;
                continue;
            }
            EXPECT_GE(nbVertex, 2);
            validRings++;
            delete[] pts;
        }
        // reading a ring twice or out of range must not destroy anything
        int nbVertex = -1;
        EXPECT_EQ(shp.GetNextDataPolygon(nbRings, nbVertex), nullptr);
        EXPECT_EQ(shp.GetNextDataPolygon(-1, nbVertex), nullptr);
    }
    EXPECT_EQ(ringCounts, (std::vector<int>{2, 2}));
    EXPECT_EQ(validRings, 3);
    EXPECT_EQ(invalidRings, 1);  // the single vertex hole
    EXPECT_EQ(shp.GetNextDataPolygon(0, nbRings), nullptr);  // nothing left

    // second pass: stop in the middle, then reuse the object (the feature kept by
    // the reader must be released exactly once)
    shp.ResetReading();
    ASSERT_EQ(shp.GetNextDataPolygonInfo(oid), 2);
    OGRPolygon* current = shp.GetNextDataOGRPolygon(oid);
    ASSERT_NE(current, nullptr);
    EXPECT_EQ(current->getNumInteriorRings(), 1);
    EXPECT_TRUE(shp.SetNextFeature(true));
    EXPECT_TRUE(shp.SelectFeatureByOID(oid));

    // third pass: stop in the middle and let the destructor clean up
    shp.ResetReading();
    EXPECT_EQ(shp.GetNextDataPolygonInfo(oid), 2);
}

TEST_F(TestGISDataRobustness, GetNextGeometryDoesNotStopOnNullShapes) {
    tmGISDataVectorSHPMemory shp;
    ASSERT_TRUE(shp.CreateFile(wxFileName("robustness_geometries"), 0));
    OGRLayer* layer = shp.GetLayerRef();

    AddFeature(layer, FromWkt("LINESTRING (0 0,1 1)"));
    AddFeature(layer, nullptr);
    AddFeature(layer, nullptr);
    AddFeature(layer, FromWkt("LINESTRING (2 2,3 3)"));

    shp.ResetReading();
    int nbGeometries = 0;
    long oid = 0;
    OGRGeometry* geom = nullptr;
    while ((geom = shp.GetNextGeometry(false, oid)) != nullptr && nbGeometries < kMaxIterations) {
        EXPECT_NE(oid, wxNOT_FOUND);
        nbGeometries++;
        OGRGeometryFactory::destroyGeometry(geom);
    }
    EXPECT_EQ(nbGeometries, 2);
    EXPECT_EQ(oid, wxNOT_FOUND);
}

TEST_F(TestGISDataRobustness, SearchFunctionsHandleNullShapes) {
    tmGISDataVectorSHPMemory shp;
    ASSERT_TRUE(shp.CreateFile(wxFileName("robustness_search"), 0));
    OGRLayer* layer = shp.GetLayerRef();

    AddFeature(layer, FromWkt("LINESTRING (0 0,1 1)"));
    AddFeature(layer, nullptr);
    AddFeature(layer, FromWkt("LINESTRING (10 10,11 11)"));

    // run twice: features (and their geometries) must stay intact between searches
    for (int pass = 0; pass < 2; pass++) {
        wxArrayLong* found = shp.SearchData(tmRealRect(-1, -1, 2, 2), 0);
        ASSERT_NE(found, nullptr);
        EXPECT_EQ(found->GetCount(), 1u) << "pass " << pass;
        delete found;

        wxArrayLong* all = shp.GetAllData();
        ASSERT_NE(all, nullptr);
        EXPECT_EQ(all->GetCount(), 3u) << "pass " << pass;
        delete all;

        wxArrayRealPoints snapped;
        EXPECT_TRUE(shp.GetSnapCoord(wxRealPoint(10, 10), 0.5, snapped, tmSNAPPING_VERTEX)) << "pass " << pass;
        ASSERT_EQ(snapped.GetCount(), 1u);
        EXPECT_DOUBLE_EQ(snapped.Item(0).x, 10);
        EXPECT_DOUBLE_EQ(snapped.Item(0).y, 10);
    }
}

TEST_F(TestGISDataRobustness, PaletteRasterWithValuesOutsideColorTable) {
    // The MEM driver keeps the color table as it is (GeoTIFF pads it to 256 entries).
    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("MEM");
    ASSERT_NE(driver, nullptr);
    GDALDataset* dataset = driver->Create("", 4, 4, 1, GDT_Byte, nullptr);
    ASSERT_NE(dataset, nullptr);
    double geoTransform[6] = {0, 1, 0, 4, 0, -1};
    dataset->SetGeoTransform(geoTransform);

    GDALRasterBand* band = dataset->GetRasterBand(1);
    GDALColorTable colorTable;
    GDALColorEntry red = {255, 0, 0, 255};
    GDALColorEntry green = {0, 255, 0, 255};
    colorTable.SetColorEntry(0, &red);
    colorTable.SetColorEntry(1, &green);
    ASSERT_EQ(band->SetColorTable(&colorTable), CE_None);
    band->SetColorInterpretation(GCI_PaletteIndex);
    ASSERT_EQ(band->GetColorTable()->GetColorEntryCount(), 2);

    GByte pixels[16];
    for (int i = 0; i < 16; i++) {
        pixels[i] = (GByte)i;  // only 0 and 1 are in the palette
    }
    ASSERT_EQ(band->RasterIO(GF_Write, 0, 0, 4, 4, pixels, 4, 4, GDT_Byte, 0, 0), CE_None);

    tmGISDataRasterTIFF raster;
    raster.UseExisting(_T("palette_out_of_range.mem"), dataset);  // takes ownership

    tmRealRect extent = raster.GetMinimalBoundingRectangle();
    ASSERT_NE(extent, tmRealRect(0, 0, 0, 0));
    ASSERT_TRUE(raster.SetSpatialFilter(extent, 0));
    ASSERT_TRUE(raster.IsImageInsideVisibleArea());

    unsigned char* img = nullptr;
    unsigned char* mask = nullptr;
    unsigned int imgLen = 0;
    unsigned int maskLen = 0;
    EXPECT_EQ(raster.GetImageData(&img, &imgLen, &mask, &maskLen, wxSize(4, 4)), CE_None);
    ASSERT_NE(img, nullptr);
    ASSERT_EQ(imgLen, 48u);

    // pixel 0: red, pixel 1: green, others: outside the palette -> black
    EXPECT_EQ(img[0], 255);
    EXPECT_EQ(img[1], 0);
    EXPECT_EQ(img[2], 0);
    EXPECT_EQ(img[3], 0);
    EXPECT_EQ(img[4], 255);
    EXPECT_EQ(img[5], 0);
    for (unsigned int i = 6; i < imgLen; i++) {
        EXPECT_EQ(img[i], 0) << "at byte " << i;
    }

    CPLFree(img);
    CPLFree(mask);
}

// ListGenReportWithDialog::ImportParsedFileToListCtrl() relies on ParseNextLine()
// returning the number of values, to skip lines that would make
// AddingValueToArray() read missing values.
TEST(TextParserShortLines, ParseNextLineReturnsNumberOfValues) {
    wxFileName myFileName(g_TestPathEXPORT, _T("test_parser_short_lines.txt"));
    {
        wxFile myFile(myFileName.GetFullPath(), wxFile::write);
        ASSERT_TRUE(myFile.IsOpened());
        // TextParserTxtFileComma uses semicolons ("Semi-colon delimited text files")
        myFile.Write(_T("code1;desc1\n\ncode2\ncode3;desc3\n"));
    }

    TextParserTxtFileComma myParser(myFileName.GetFullPath());
    ASSERT_TRUE(myParser.OpenParseFile());
    myParser.SetNumberOfFields(2);
    EXPECT_TRUE(myParser.CheckFileToParse());
    ASSERT_EQ(myParser.GetLineCount(), 4);

    std::vector<int> nbValues;
    for (int i = 0; i < myParser.GetLineCount(); i++) {
        wxArrayString myValues;
        nbValues.push_back(myParser.ParseNextLine(myValues));
        EXPECT_EQ((int)myValues.GetCount(), nbValues.back());
    }
    EXPECT_EQ(nbValues, (std::vector<int>{2, 0, 1, 2}));
    EXPECT_TRUE(myParser.CloseParseFile());
    wxRemoveFile(myFileName.GetFullPath());
}
