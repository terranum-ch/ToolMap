/***************************************************************************
 database.cpp
 Basic function for connecting a MySQL embedded database
 -------------------
 copyright            : (C) 2007 CREALP Lucien Schreiber
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

/*!
    @file database.cpp
    @brief code for the class DataBase

 The Database class is used for Opening, creating and processing request
 to a MySQL embedded Database.
    @author Lucien Schreiber (c) CREALP 2007
*/

#if defined(__GNUG__) && !defined(NO_GCC_PRAGMA)
#pragma implementation "database.cpp"
#endif

// For compilers that support precompilation, includes "wx/wx.h".
#include <wx/wxprec.h>

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#include <wx/filename.h>  // to create the database path and name.
#include <wx/stdpaths.h>  // std path for logging too.

#include "database.h"
#include "databaseresult.h"

DataBase::DataBase(const wxString& errmsgpath) {
    m_IsDatabaseOpened = false;
    m_IsLibraryStarted = false;
    m_IsDatabaseConnected = false;
    m_MySQL = nullptr;
    m_MySQLRes = nullptr;
    m_DBName = wxEmptyString;
    m_DBPath = wxEmptyString;
    m_ErrMsgPath = errmsgpath;
}

DataBase::~DataBase() {
    if (DBResultsNotNull()) DataBaseClearResults();

    if (m_IsLibraryStarted) {
        DBLibraryEnd();
        m_IsLibraryStarted = false;
    }
}

bool DataBase::DBLibraryInit(const wxString& datadir) {
    // path validity
    wxFileName myValidPath(datadir, _T(""));
    if (!myValidPath.IsDirReadable()) {
        wxLogError(_("Directory : %s doesn't exists or isn't readable"), datadir.c_str());
        return false;
    }

    // get application path
    wxFileName f(wxStandardPaths::Get().GetExecutablePath());
    wxFileName windows_msg_path(f.GetPath(), "mysql", "");

    // init library parameters
    wxString mylanguagedir;
    if (m_ErrMsgPath != wxEmptyString) {
        mylanguagedir = _T("--lc-messages-dir=") + m_ErrMsgPath;
    } else {
#if defined(__WINDOWS__)
        // mylanguagedir = "--lc-messages-dir=./mysql";
        mylanguagedir = "--lc-messages-dir=" + windows_msg_path.GetFullPath();
#elif defined(__WXMAC__)
        mylanguagedir = "--lc-messages-dir=./ToolMap.app/Contents/mysql";
#else
        // Linux standard with MySQL installed with package manager.
        // mylanguagedir = "--skip-grant-tables";

        // version 5.6.36 compiled, not system.
        mylanguagedir = "--lc-messages-dir=" + windows_msg_path.GetFullPath();
#endif
    }

    wxFileName my_debug_log_filename(wxStandardPaths::Get().GetAppDocumentsDir(), _T("toolmap_mysql_log.sql"));
    wxFileName my_debug_err_filename(wxStandardPaths::Get().GetAppDocumentsDir(), _T("toolmap_mysql_err.err"));

    wxConfigBase* pconfig = wxFileConfig::Get();
    wxASSERT(pconfig);

    // server settings
    wxArrayString server_args_array;
    server_args_array.Add("this_program");  // this string is not used but mandatory
    server_args_array.Add("--datadir=" + myValidPath.GetPath(wxPATH_GET_VOLUME, wxPATH_NATIVE));
    server_args_array.Add(mylanguagedir);
    server_args_array.Add("--character-set-server=utf8");
    server_args_array.Add("--default-storage-engine=MyISAM");
    server_args_array.Add("--default-tmp-storage-engine=MyISAM");
    // server_args_array.Add("--skip-innodb"); // this option isn't working with mariadb

    // debug : log queries
    if (pconfig->ReadBool("DEBUG/log_mysql_queries", false)) {
        server_args_array.Add("--general-log=1");
        server_args_array.Add("--general-log-file=" + my_debug_log_filename.GetFullPath());
        wxLogMessage("Log queries path: %s", my_debug_log_filename.GetFullPath());
    }

    // debug : log errors
    if (pconfig->ReadBool("DEBUG/log_mysql_errors", false)) {
        server_args_array.Add("--log-error=" + my_debug_err_filename.GetFullPath());
        wxLogMessage("Log errors path: %s", my_debug_err_filename.GetFullPath());
    }

    // convert server arguments array to char
    if (server_args_array.GetCount() >= 255) {
        wxLogError("The number of arguments is superior to 255. Please contact the developper.");
        return false;
    }
    char* my_args[255];
    for (int i = 0; i < server_args_array.GetCount(); i++) {
        my_args[i] = const_cast<char*>((const char*)server_args_array[i].mb_str());
    }

    char const* server_groups[] = {"embedded", "server", "this_program_SERVER", (char*)nullptr};
    int myReturn = mysql_library_init(server_args_array.GetCount(), &my_args[0], const_cast<char**>(server_groups));
    if (myReturn != 0) {
        wxLogError(DataBaseGetLastError());
        return false;
    }

    m_MySQL = mysql_init(nullptr);
    mysql_options(m_MySQL, MYSQL_OPT_USE_EMBEDDED_CONNECTION, nullptr);
    mysql_options(m_MySQL, MYSQL_SET_CHARSET_NAME, "utf8");
    wxFileName myLibraryDataDir(myValidPath);
    myLibraryDataDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
    m_LibraryDataDir = myLibraryDataDir.GetPath(wxPATH_GET_VOLUME, wxPATH_NATIVE);
    return true;
}

void DataBase::DBLibraryEnd() {
    if (DBResultsNotNull()) DataBaseClearResults();

    m_DBName = wxEmptyString;
    m_DBPath = wxEmptyString;
    m_LibraryDataDir = wxEmptyString;
    m_IsDatabaseOpened = false;
    m_IsDatabaseConnected = false;

    mysql_close(m_MySQL);
    m_MySQL = nullptr;
    mysql_library_end();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
/// @brief Start the embedded server for datadir
/// The datadir of the embedded server is set at mysql_library_init() only. If the library was
/// already started with another datadir, the server is stopped and started again (needs the
/// patched mariadb-embedded that supports mysql_library_end() / mysql_library_init() cycles).
////////////////////////////////////////////////////////////////////////////////////////////////////
bool DataBase::DBLibraryStart(const wxString& datadir) {
    if (m_IsLibraryStarted) {
        wxFileName myActualPath(datadir, "");
        myActualPath.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
        if (myActualPath.SameAs(wxFileName(m_LibraryDataDir, ""))) {
            return true;
        }
        wxLogDebug("Restarting the database library: '%s' -> '%s'", m_LibraryDataDir, myActualPath.GetPath());
        DBLibraryEnd();
        m_IsLibraryStarted = false;
    }

    m_IsLibraryStarted = DBLibraryInit(datadir);
    return m_IsLibraryStarted;
}

wxString DataBase::DataBaseGetLastError() {
    return wxString::Format(_("MySQL Error : %s"), wxString(mysql_error(m_MySQL)));
}

bool DataBase::DataBaseCreateNew(const wxString& datadir, const wxString& name) {
    m_IsDatabaseConnected = false;
    m_DBName = wxEmptyString;

    // init the library if needed, restart it if datadir changed
    if (!DBLibraryStart(datadir)) {
        return false;
    }

    // check if database path already exists
    wxFileName mydb_path(datadir, name);
    if (mydb_path.Exists()) {
        wxLogError(_("Database: '%s' already exists!"), mydb_path.GetFullPath());
        return false;
    }

    if (!m_IsDatabaseOpened) {
        if (mysql_real_connect(m_MySQL, NULL, NULL, NULL, (const char*)wxEmptyString, 3309, NULL,
                               CLIENT_MULTI_STATEMENTS) == NULL) {
            wxLogError(DataBaseGetLastError());
            return false;
        }
        m_IsDatabaseOpened = true;
    }

    m_IsDatabaseConnected = true;
    wxString myDBNewQuery(name);
    myDBNewQuery.Prepend(_T("CREATE DATABASE "));
    myDBNewQuery.Append(_T(" DEFAULT CHARACTER SET utf8 COLLATE utf8_general_ci;"));
    if (!DataBaseQueryNoResults(myDBNewQuery)) {
        wxLogError(_("Error creating database : ") + name);
        return false;
    }

    return DataBaseOpen(datadir, name);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
/// @brief Open a mysql / mariadb database
///  This function performs the following work:
/// 1. Initialize the mysql library if necessary, restart it if datadir changed.
/// 2. Check that the database directory exists.
/// 3. Refresh or open the connection and select the database.
///    @param[out] bool  return true if opening is working
///    @param[in] datadir  path of the database
///    @param[in] name name of the database
////////////////////////////////////////////////////////////////////////////////////////////////////
bool DataBase::DataBaseOpen(const wxString& datadir, const wxString& name) {
    m_IsDatabaseConnected = false;
    m_DBName = wxEmptyString;

    // init the library if needed, restart it if datadir changed
    if (!DBLibraryStart(datadir)) {
        return false;
    }

    // check if database path exists
    wxFileName mydb_path(datadir, name);
    if (!mydb_path.Exists()) {
        wxLogError(_("Database: '%s' didn't exists!"), mydb_path.GetFullPath());
        return false;
    }

    if(m_IsDatabaseOpened){
        mysql_refresh(m_MySQL, REFRESH_TABLES);
        //mysql_refresh(m_MySQL, REFRESH_LOG);
        mysql_refresh(m_MySQL, REFRESH_HOSTS);
        mysql_refresh(m_MySQL, REFRESH_STATUS);
        mysql_refresh(m_MySQL, REFRESH_THREADS);
        //mysql_close(m_MySQL);
        //m_MySQL = mysql_init(nullptr);
        //m_IsDatabaseOpened = false;
    }
    if (!m_IsDatabaseOpened) {
        if (mysql_real_connect(m_MySQL, NULL, NULL, NULL, (const char*)name.mb_str(wxConvUTF8), 3309, NULL,
                               CLIENT_MULTI_STATEMENTS) == NULL) {
            wxLogError(DataBaseGetLastError());
            return false;
        }
        m_IsDatabaseOpened = true;
    }

    m_IsDatabaseConnected = true;
    if (!DataBaseQueryNoResults(wxString::Format("USE %s", name))) {
        return false;
    }
    wxLogDebug(_("Opening database : ") + name);
    m_DBName = name;
    m_DBPath = datadir;
    return true;
}

bool DataBase::DataBaseDelete() {
    if (!DBIsDataBaseReady()) return false;
    wxLogMessage(_T("DROP DATABASE ") + DataBaseGetName());
    if (!DataBaseQuery(_T("DROP DATABASE ") + DataBaseGetName())) return false;

    long ldeltables = wxNOT_FOUND;
    if (DataBaseGetNextResult(ldeltables)) {
        wxLogDebug(_T("%ld tables deleted"), ldeltables);
    }

    DataBaseClearResults();
    return true;
}

wxString DataBase::DataBaseGetName() {
    return m_DBName;
}

wxString DataBase::DataBaseGetPath() {
    if (!m_IsDatabaseConnected) {
        return wxEmptyString;
    }
    return m_DBPath;
}

wxString DataBase::DataBaseGetSize(int precision, const wxString& failmsg) {
    if (!DBIsDataBaseReady()) return failmsg;

    wxFileName myDBFileName(DataBaseGetPath(), DataBaseGetName());
    if (!myDBFileName.IsOk()) return failmsg;

    wxArrayString mySkipedFiles;
    wxULongLong myDBDirSize = wxDir::GetTotalSize(myDBFileName.GetFullPath(), &mySkipedFiles);
    if (mySkipedFiles.GetCount() > 0) {
        wxLogMessage(_T("%d files skipped, size may not be 100% accurate"), mySkipedFiles.GetCount());
    }

    wxString myDBStringSize = wxFileName::GetHumanReadableSize(myDBDirSize, failmsg, precision);
    return myDBStringSize;
}

wxString DataBase::DataBaseGetVersion() {
    return wxString(mysql_get_client_info(), wxConvUTF8);
}

/***************************************************************************/ /**
  @brief Init internal variables for new thread
  @details Call this function to init internal values for each new
  thread.
  @return TRUE if thread init success, FALSE in case of faillure. An
  LogDebug message is also issued
  @author Lucien Schreiber (c) CREALP 2008
  @date 24 July 2008
  *******************************************************************************/
bool DataBase::DataBaseThreadInit() {
    if (mysql_thread_init() == 0) {
        return true;
    } else {
        // try to get the last error
        wxLogError(DataBaseGetLastError());
        return false;
    }
}

/***************************************************************************/ /**
  @brief End internal variables for new thread
  @details Call this function for each thread you have called
  DataBase::DataBaseNewThreadInit()
  @author Lucien Schreiber (c) CREALP 2008
  @date 24 July 2008
  *******************************************************************************/
void DataBase::DataBaseThreadEnd() {
    mysql_thread_end();
}

bool DataBase::DataBaseHasResults() {
    if (!DBResultsNotNull()) return false;

    long lrow = 0;
    if (!DataBaseGetResultSize(nullptr, &lrow)) {
        wxLogError(_T("Unable to compute number of results"));
    }

    if (lrow <= 0) {
        DataBaseClearResults();
        return false;
    }

    return true;
}

void DataBase::DataBaseClearResults() {
    if (m_MySQLRes != nullptr) {
        mysql_free_result(m_MySQLRes);
        m_MySQLRes = nullptr;
    }
}

bool DataBase::DataBaseGetResultSize(unsigned int* pcols, long* prows) {
    if (!DBIsDataBaseReady()) return false;

    if (!DBResultsNotNull()) return false;

    if (pcols != nullptr) *pcols = mysql_num_fields(m_MySQLRes);

    if (prows != nullptr) *prows = mysql_num_rows(m_MySQLRes);

    return true;
}

bool DataBase::DataBaseGetNextResult(wxString& result) {
    result = wxEmptyString;

    MYSQL_ROW record = nullptr;
    if (!DBGetNextRecord(record)) return false;

    result = wxString(record[0], wxConvUTF8);
    return true;
}

bool DataBase::DataBaseGetNextResult(wxArrayString& results) {
    results.Clear();

    MYSQL_ROW record = nullptr;
    if (!DBGetNextRecord(record)) return false;

    unsigned int myCols = 0;
    DataBaseGetResultSize(&myCols, nullptr);
    if (myCols == 1) {
        wxLogDebug(
            _T("Only one columns returned, use the ")
            _T("DataBaseGetNextResult(wxString) function instead of this one"));
    }

    for (unsigned int i = 0; i < myCols; i++) {
        results.Add(wxString(record[i], wxConvUTF8));
    }
    return true;
}

bool DataBase::DataBaseGetNextResult(long& result) {
    result = wxNOT_FOUND;

    MYSQL_ROW record = nullptr;
    if (!DBGetNextRecord(record)) return false;

    if (!record[0]) return false;

    result = atol(record[0]);
    return true;
}

bool DataBase::DataBaseGetNextResult(wxArrayLong& results) {
    results.Clear();

    MYSQL_ROW record = nullptr;
    if (!DBGetNextRecord(record)) return false;

    unsigned int myCols = 0;
    DataBaseGetResultSize(&myCols, nullptr);
    if (myCols == 1) {
        wxLogDebug(
            _T("Only one columns returned, use the ")
            _T("DataBaseGetNextResult(long) function instead of this one"));
    }

    // NULL values are returned as wxNOT_FOUND to keep the column positions
    for (unsigned int i = 0; i < myCols; i++) {
        results.Add(record[i] != nullptr ? atol(record[i]) : wxNOT_FOUND);
    }
    return true;
}

bool DataBase::DataBaseGetNextResult(wxDouble& result) {
    result = 0.0;

    MYSQL_ROW record = NULL;
    if (!DBGetNextRecord(record)) return false;
    if (record[0] == nullptr) return false;
    wxString myStringDouble(record[0]);
    myStringDouble.ToCDouble(&result);
    return true;
}

bool DataBase::DataBaseGetNextResult(wxArrayDouble& results) {
    results.Clear();

    MYSQL_ROW record = NULL;
    if (!DBGetNextRecord(record)) return false;

    unsigned int myCols = 0;
    DataBaseGetResultSize(&myCols, NULL);
    if (myCols == 1) {
        wxLogDebug(
            _T("Only one columns returned, use the ")
            _T("DataBaseGetNextResult(double) function instead of this one"));
    }

    for (unsigned int i = 0; i < myCols; i++) {
        wxDouble myDouble = 0.0;
        wxString myDoubleString(record[i]);
        myDoubleString.ToCDouble(&myDouble);
        results.Add(myDouble);
    }
    return true;
}

bool DataBase::DataBaseGetNextRowResult(MYSQL_ROW& row, tmArrayULong& lengths) {
    row = NULL;
    lengths.Clear();

    if (!DBGetNextRecord(row)) return false;

    unsigned int myNumFields = mysql_field_count(m_MySQL);
    wxASSERT(myNumFields > 0);

    unsigned long* myTempLength = mysql_fetch_lengths(m_MySQLRes);
    if (myTempLength == nullptr) {
        wxLogError(_("Unable to get the length of the result columns"));
        row = NULL;
        return false;
    }

    for (unsigned int i = 0; i < myNumFields; i++) lengths.Add(myTempLength[i]);

    // delete [] myTempLength; (not needed ?)
    return true;
}

bool DataBase::DataBaseGetResults(wxArrayString& results) {
    results.Clear();
    MYSQL_ROW record = NULL;

    while (1) {
        if (!DBGetNextRecord(record)) break;

        results.Add(wxString(record[0], wxConvUTF8));
    }

    DataBaseClearResults();
    switch (results.GetCount()) {
        case 0:
            return false;

        case 1:
            // wxLogDebug(_T("Only one value returned, maybe should use the")
            //    _T(" DataBaseGetNextResult(wxString) function instead ?"));
            break;

        default:
            break;
    }
    return true;
}

bool DataBase::DataBaseGetResults(wxArrayLong& results) {
    results.Clear();
    MYSQL_ROW record = NULL;

    while (1) {
        if (!DBGetNextRecord(record)) break;

        // NULL values are skipped (e.g. MAX() on an empty table)
        if (record[0] == nullptr) continue;
        results.Add(atol(record[0]));
    }

    DataBaseClearResults();
    switch (results.GetCount()) {
        case 0:
            return false;
            break;

        case 1:
            // wxLogDebug(_T("Only one value returned, maybe should use the")
            //    _T(" DataBaseGetNextResult(long) function instead ?"));
            break;

        default:
            break;
    }
    return true;
}

bool DataBase::DataBaseGetResults(wxArrayDouble& results) {
    results.Clear();
    MYSQL_ROW record = NULL;

    while (1) {
        if (!DBGetNextRecord(record)) break;

        // NULL values are skipped (e.g. MAX() on an empty table)
        if (record[0] == nullptr) continue;
        results.Add(atof(record[0]));
    }

    DataBaseClearResults();
    switch (results.GetCount()) {
        case 0:
            return false;
            break;

        case 1:
            // wxLogDebug(_T("Only one value returned, maybe should use the")
            //    _T(" DataBaseGetNextResult(double) function instead ?"));
            break;

        default:
            break;
    }
    return true;
}

bool DataBase::DataBaseGetResults(DataBaseResult* results) {
    if (!DBIsDataBaseReady()) return false;

    if (!DBResultsNotNull()) return false;

    wxASSERT(results);
    wxASSERT(m_MySQLRes);
    results->Create(&m_MySQLRes);
    return true;
}

bool DataBase::DataBaseQueryNoResults(const wxString& query, bool logerror) {
    if (!DBIsDataBaseReady()) return false;

    if (DBResultsNotNull()) {
        wxASSERT_MSG(0, _T("Not able to run query, results were not cleared"));
        wxLogError(_("Not able to run query, results were not cleared"));
        return false;
    }

    if (query.IsEmpty()) {
        wxLogError(_("Trying to run empty query"));
        return false;
    }

    if (mysql_query(m_MySQL, query.mb_str(wxConvUTF8)) != 0) {
        if (logerror) {
            wxLogError(DataBaseGetLastError());
        } else {
            wxLogMessage(DataBaseGetLastError());
        }
        return false;
    }

    m_MySQLRes = mysql_store_result(m_MySQL);
    DataBaseClearResults();
    return true;
}

bool DataBase::DataBaseQuery(const wxString& query, bool logerror) {
    if (!DBIsDataBaseReady()) return false;

    if (DBResultsNotNull()) {
        wxASSERT_MSG(0, _T("Not able to run query, results were not cleared"));
        wxLogError(_("Not able to run query, results were not cleared"));
        return false;
    }

    if (mysql_query(m_MySQL, query.mb_str(wxConvUTF8)) != 0) {
        if (logerror) {
            wxLogError(DataBaseGetLastError());
        }
        return false;
    }
    m_MySQLRes = mysql_store_result(m_MySQL);
    return true;
}

int DataBase::DataBaseQueriesNumber(const wxString& query) {
    wxStringTokenizer tokenizer(query, _T(";"), wxTOKEN_DEFAULT);
    return tokenizer.CountTokens();
}

long DataBase::DataBaseGetLastInsertedID() {
    long myIID = wxNOT_FOUND;
    if (!DBIsDataBaseReady()) {
        return myIID;
    }

    myIID = mysql_insert_id(m_MySQL);
    if (myIID == 0) {
        myIID = wxNOT_FOUND;
    }

    return myIID;
}

long DataBase::DataBaseGetAffectedRows() {
    long myAffected = wxNOT_FOUND;
    if (!DBIsDataBaseReady()) {
        return myAffected;
    }

    myAffected = mysql_affected_rows(m_MySQL);
    return myAffected;
}

bool DataBase::DataBaseStringEscapeQuery(const wxString& query, wxString& results) {
    results.Clear();

    if (query.IsEmpty()) {
        wxLogError(_("Trying to escape an empty query !"));
        return false;
    }

    results = DataBaseEscapeString(query);
    return true;
}

wxString DataBase::DataBaseEscapeString(const wxString& value) {
    // Same characters as mysql_real_escape_string(). The backslash must be
    // escaped too: otherwise a value ending with '\' escapes the closing quote,
    // and the rest of the statement (multi-statements are enabled) is injectable.
    wxString myEscaped;
    myEscaped.reserve(value.length() + 8);
    for (wxString::const_iterator it = value.begin(); it != value.end(); ++it) {
        const wxUniChar c = *it;
        switch (c.GetValue()) {
            case '\\':
                myEscaped << _T("\\\\");
                break;
            case '\'':
                myEscaped << _T("\\'");
                break;
            case '"':
                myEscaped << _T("\\\"");
                break;
            case '\0':
                myEscaped << _T("\\0");
                break;
            case '\n':
                myEscaped << _T("\\n");
                break;
            case '\r':
                myEscaped << _T("\\r");
                break;
            case 0x1A:  // Ctrl-Z, end of file on Windows
                myEscaped << _T("\\Z");
                break;
            default:
                myEscaped << c;
                break;
        }
    }
    return myEscaped;
}

bool DataBase::DBIsDataBaseReady() {
    if (!m_IsLibraryStarted) {
        wxLogError(_("MySQL library not started"));
        return false;
    }

    if (!m_IsDatabaseOpened) {
        wxLogError(_("No database open"));
        return false;
    }
    return true;
}

bool DataBase::DBGetNextRecord(MYSQL_ROW& record) {
    if (!DBIsDataBaseReady()) return false;

    if (!DBResultsNotNull()) return false;

    record = mysql_fetch_row(m_MySQLRes);

    return record != NULL;
}

bool DataBase::DBResultsNotNull() {
    return m_MySQLRes != NULL;
}
