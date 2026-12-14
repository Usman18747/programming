/*
 * ============================================================================
 *  Student Management System - Programming Fundamentals Lab (CS111L)
 *  C++ Winsock HTTP Backend + Pure HTML & CSS Interface (Zero JavaScript)
 *  Uses fixed-size arrays & structures (NO STL vectors).
 * ============================================================================
 */

#define _WIN32_WINNT 0x0601
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <cctype>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

// ============================================================================
// Constants, Enumerations & Structures
// ============================================================================
const int PORT = 8080;
const int MAX_STUDENTS = 600;
const int MAX_ASSIGNMENTS = 50;
const int MAX_SUBMISSIONS = 2000;
const int MAX_PARAMS = 30;
const int MAX_SUBJECTS = 5;
const int NUM_DEPTS = 5;

const string STUDENTS_FILE = "students.txt";
const string ASSIGNMENTS_FILE = "assignments.txt";
const string SUBMISSIONS_FILE = "submissions.txt";

const string SUBJECT_NAMES[MAX_SUBJECTS] = {
    "PF", "ICT", "Calculus", "English", "Physics"
};

const string DEPT_NAMES[NUM_DEPTS] = {
    "CS", "SE", "AI", "DS", "Cyber"
};

enum AcademicStanding {
    PROBATION = 0,
    GOOD_STANDING = 1,
    DEANS_LIST = 2
};

struct FormParam {
    string key;
    string value;
};

struct Student {
    int rollNo;
    string name;
    string department;
    int semester;
    float marks[MAX_SUBJECTS]; // 1-D array inside structure
    float gpa;
    int totalClasses;
    int attendedClasses;
};

struct Assignment {
    int id;
    string subject;
    string title;
    string dueDate;
    int maxMarks;
    string status;
};

struct Submission {
    int rollNo;
    int assignId;
    float score;
};

// ============================================================================
// String, Parsing & HTML Safety Helpers
// ============================================================================
string trimString(const string& str) {
    size_t start = 0;
    while (start < str.length() && isspace(static_cast<unsigned char>(str[start]))) {
        start++;
    }
    size_t end = str.length();
    while (end > start && isspace(static_cast<unsigned char>(str[end - 1]))) {
        end--;
    }
    return str.substr(start, end - start);
}

string toLowerString(string str) {
    for (size_t i = 0; i < str.length(); i++) {
        str[i] = static_cast<char>(tolower(static_cast<unsigned char>(str[i])));
    }
    return str;
}

string intToStr(int num) {
    ostringstream oss;
    oss << num;
    return oss.str();
}

string formatDecimal(double value, int precision) {
    ostringstream oss;
    oss << fixed << setprecision(precision) << value;
    return oss.str();
}

string sanitizePipe(string value) {
    for (size_t i = 0; i < value.length(); i++) {
        if (value[i] == '|') {
            value[i] = '-';
        }
    }
    return trimString(value);
}

string escapeHtml(const string& input) {
    string out;
    out.reserve(input.length());
    for (size_t i = 0; i < input.length(); i++) {
        switch (input[i]) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default:   out += input[i]; break;
        }
    }
    return out;
}

string urlDecode(const string& encoded) {
    string decoded;
    for (size_t i = 0; i < encoded.length(); i++) {
        if (encoded[i] == '+') {
            decoded += ' ';
        } else if (encoded[i] == '%' && i + 2 < encoded.length()) {
            string hexStr = encoded.substr(i + 1, 2);
            char ch = static_cast<char>(strtol(hexStr.c_str(), NULL, 16));
            decoded += ch;
            i += 2;
        } else {
            decoded += encoded[i];
        }
    }
    return decoded;
}

string urlEncode(const string& raw) {
    ostringstream oss;
    for (size_t i = 0; i < raw.length(); i++) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            oss << c;
        } else if (c == ' ') {
            oss << '+';
        } else {
            oss << '%' << uppercase << hex << setw(2) << setfill('0') << static_cast<int>(c);
        }
    }
    return oss.str();
}

void replaceAll(string& target, const string& placeholder, const string& replacement) {
    size_t pos = 0;
    while ((pos = target.find(placeholder, pos)) != string::npos) {
        target.replace(pos, placeholder.length(), replacement);
        pos += replacement.length();
    }
}

string readTextFile(const string& path) {
    ifstream inFile(path.c_str(), ios::binary);
    if (!inFile.is_open()) {
        return "";
    }
    ostringstream oss;
    oss << inFile.rdbuf();
    return oss.str();
}

// ============================================================================
// Form Parameter Parsing (Fixed Array instead of vector)
// ============================================================================
void parseFormParams(const string& data, FormParam params[], int& paramCount) {
    paramCount = 0;
    if (data.empty()) return;

    stringstream ss(data);
    string pair;
    while (getline(ss, pair, '&') && paramCount < MAX_PARAMS) {
        size_t eqPos = pair.find('=');
        if (eqPos == string::npos) {
            params[paramCount].key = urlDecode(pair);
            params[paramCount].value = "";
        } else {
            params[paramCount].key = urlDecode(pair.substr(0, eqPos));
            params[paramCount].value = urlDecode(pair.substr(eqPos + 1));
        }
        paramCount++;
    }
}

string getParam(const FormParam params[], int paramCount, const string& targetKey) {
    for (int i = 0; i < paramCount; i++) {
        if (params[i].key == targetKey) {
            return params[i].value;
        }
    }
    return "";
}

bool tryParseInt(const string& s, int minVal, int maxVal, int& outVal) {
    string trimmed = trimString(s);
    if (trimmed.empty()) return false;
    stringstream ss(trimmed);
    int val;
    char extra;
    if (!(ss >> val) || (ss >> extra)) return false;
    if (val < minVal || val > maxVal) return false;
    outVal = val;
    return true;
}

bool tryParseFloat(const string& s, float minVal, float maxVal, float& outVal) {
    string trimmed = trimString(s);
    if (trimmed.empty()) return false;
    stringstream ss(trimmed);
    float val;
    char extra;
    if (!(ss >> val) || (ss >> extra)) return false;
    if (val < minVal || val > maxVal) return false;
    outVal = val;
    return true;
}

// ============================================================================
// Academic Calculations, Lookup & Pointer Helpers
// ============================================================================
float marksToGradePoints(float mark) {
    if (mark >= 85.0f) return 4.0f;
    else if (mark >= 80.0f) return 3.67f;
    else if (mark >= 75.0f) return 3.33f;
    else if (mark >= 70.0f) return 3.00f;
    else if (mark >= 65.0f) return 2.67f;
    else if (mark >= 60.0f) return 2.33f;
    else if (mark >= 55.0f) return 2.00f;
    else if (mark >= 50.0f) return 1.67f;
    else return 0.0f;
}

float calculateGPA(const float studentMarks[], int subjectCount) {
    float totalPoints = 0.0f;
    for (int i = 0; i < subjectCount; i++) {
        totalPoints += marksToGradePoints(studentMarks[i]);
    }
    return totalPoints / subjectCount;
}

float calculateAttendancePercent(int totalCls, int attendedCls) {
    if (totalCls <= 0) return 0.0f;
    return (static_cast<float>(attendedCls) / totalCls) * 100.0f;
}

// Uses NESTED IF to determine standing & attendance note
AcademicStanding getAcademicStanding(float gpa) {
    if (gpa >= 3.50f) return DEANS_LIST;
    else if (gpa >= 2.00f) return GOOD_STANDING;
    else return PROBATION;
}

string getEligibilityStatus(float gpa, float attPercent) {
    if (gpa >= 2.00f) {
        if (attPercent >= 75.0f) return "Eligible";
        else return "Low Attendance";
    } else {
        if (attPercent >= 75.0f) return "Probation";
        else return "Critical";
    }
}

string standingToString(AcademicStanding standing) {
    switch (standing) {
        case DEANS_LIST:    return "Dean's List";
        case GOOD_STANDING: return "Good Standing";
        case PROBATION:     return "Probation";
        default:            return "Unknown";
    }
}

string standingBadgeClass(AcademicStanding standing) {
    switch (standing) {
        case DEANS_LIST:    return "badge-success";
        case GOOD_STANDING: return "badge-info";
        case PROBATION:     return "badge-danger";
        default:            return "badge-info";
    }
}

// Pointer parameters to compute class average and maximum GPA
void computeClassStats(const Student students[], int count, float* avgOut, float* maxOut) {
    if (count <= 0) {
        *avgOut = 0.0f;
        *maxOut = 0.0f;
        return;
    }
    const Student* ptr = &students[0];
    float sum = 0.0f;
    float best = ptr->gpa;
    for (int i = 0; i < count; i++) {
        float current = (ptr + i)->gpa;
        sum += current;
        if (current > best) best = current;
    }
    *avgOut = sum / static_cast<float>(count);
    *maxOut = best;
}

int findStudentIndexLinear(const Student students[], int count, int rollNo) {
    for (int i = 0; i < count; i++) {
        if (students[i].rollNo == rollNo) return i;
    }
    return -1;
}

int findAssignmentIndex(const Assignment assignments[], int count, int assignId) {
    for (int i = 0; i < count; i++) {
        if (assignments[i].id == assignId) return i;
    }
    return -1;
}

int findSubmissionIndex(const Submission submissions[], int count, int rollNo, int assignId) {
    for (int i = 0; i < count; i++) {
        if (submissions[i].rollNo == rollNo && submissions[i].assignId == assignId) {
            return i;
        }
    }
    return -1;
}

// ============================================================================
// Sorting & Searching (Bubble Sort, Insertion Sort, Binary & Linear Search)
// ============================================================================

// Bubble Sort by Roll Number (Ascending)
void sortStudentsByRollNo(Student students[], int count) {
    for (int i = 0; i < count - 1; i++) {
        bool swapped = false;
        for (int j = 0; j < count - i - 1; j++) {
            if (students[j].rollNo > students[j + 1].rollNo) {
                Student temp = students[j];
                students[j] = students[j + 1];
                students[j + 1] = temp;
                swapped = true;
            }
        }
        if (!swapped) break;
    }
}

// Bubble Sort by Student Name (A - Z)
void sortStudentsByName(Student students[], int count) {
    for (int i = 0; i < count - 1; i++) {
        bool swapped = false;
        for (int j = 0; j < count - i - 1; j++) {
            if (toLowerString(students[j].name) > toLowerString(students[j + 1].name)) {
                Student temp = students[j];
                students[j] = students[j + 1];
                students[j + 1] = temp;
                swapped = true;
            }
        }
        if (!swapped) break;
    }
}

// Insertion Sort by GPA (High->Low or Low->High)
void sortStudentsByGPA(Student students[], int count, bool descending) {
    for (int i = 1; i < count; i++) {
        Student key = students[i];
        int j = i - 1;
        while (j >= 0 && (descending ? (students[j].gpa < key.gpa) : (students[j].gpa > key.gpa))) {
            students[j + 1] = students[j];
            j--;
        }
        students[j + 1] = key;
    }
}

// Overloaded Search 1: Binary Search by Roll Number
int searchStudent(Student students[], int count, int targetRollNo) {
    sortStudentsByRollNo(students, count);
    int low = 0;
    int high = count - 1;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        if (students[mid].rollNo == targetRollNo) return mid;
        else if (students[mid].rollNo < targetRollNo) low = mid + 1;
        else high = mid - 1;
    }
    return -1;
}

// Overloaded Search 2: Linear Search by Name (stores matching indices in array)
void searchStudent(const Student students[], int count, const string& targetName,
                   int matchIndices[], int& matchCount) {
    matchCount = 0;
    string lowerQ = toLowerString(trimString(targetName));
    for (int i = 0; i < count; i++) {
        if (toLowerString(students[i].name).find(lowerQ) != string::npos) {
            matchIndices[matchCount++] = i;
        }
    }
}

// ============================================================================
// File Handling (Load & Save to Text Files)
// ============================================================================
void saveStudentsToFile(const Student students[], int count) {
    ofstream outFile(STUDENTS_FILE.c_str());
    if (!outFile.is_open()) {
        cout << "[Error] Could not open " << STUDENTS_FILE << " for writing.\n";
        return;
    }

    for (int i = 0; i < count; i++) {
        outFile << students[i].rollNo << "|"
                << students[i].name << "|"
                << students[i].department << "|"
                << students[i].semester << "|";
        for (int s = 0; s < MAX_SUBJECTS; s++) {
            outFile << students[i].marks[s] << "|";
        }
        outFile << students[i].gpa << "|"
                << students[i].totalClasses << "|"
                << students[i].attendedClasses << "\n";
    }
    outFile.close();
}

void saveAssignmentsToFile(const Assignment assignments[], int count) {
    ofstream outFile(ASSIGNMENTS_FILE.c_str());
    if (!outFile.is_open()) return;

    for (int i = 0; i < count; i++) {
        outFile << assignments[i].id << "|"
                << assignments[i].subject << "|"
                << assignments[i].title << "|"
                << assignments[i].dueDate << "|"
                << assignments[i].maxMarks << "|"
                << assignments[i].status << "\n";
    }
    outFile.close();
}

void saveSubmissionsToFile(const Submission submissions[], int count) {
    ofstream outFile(SUBMISSIONS_FILE.c_str());
    if (!outFile.is_open()) return;

    for (int i = 0; i < count; i++) {
        outFile << submissions[i].rollNo << "|"
                << submissions[i].assignId << "|"
                << submissions[i].score << "\n";
    }
    outFile.close();
}

// Split a pipe-delimited line into a fixed string array
int splitPipeFields(const string& line, string fields[], int maxFields) {
    stringstream ss(line);
    string item;
    int idx = 0;
    while (getline(ss, item, '|') && idx < maxFields) {
        fields[idx++] = item;
    }
    return idx;
}

void setWorkingDirToExeFolder() {
    char exePath[MAX_PATH];
    DWORD len = GetModuleFileNameA(NULL, exePath, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        string pathStr(exePath);
        size_t pos = pathStr.find_last_of("\\/");
        if (pos != string::npos) {
            SetCurrentDirectoryA(pathStr.substr(0, pos).c_str());
        }
    }
}

void loadStudentsFromFile(Student students[], int& count) {
    count = 0;
    ifstream inFile(STUDENTS_FILE.c_str());
    if (!inFile.is_open()) {
        cout << "[Notice] " << STUDENTS_FILE << " not found. Starting with 0 students.\n";
        return;
    }

    string line;
    int lineNo = 0;
    while (getline(inFile, line) && count < MAX_STUDENTS) {
        lineNo++;
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line = line.substr(3);
        }
        if (trimString(line).empty()) continue;

        string fields[12];
        if (splitPipeFields(line, fields, 12) < 12) {
            cout << "[Warning] Skipping line " << lineNo << " (expected 12 '|' fields).\n";
            continue;
        }

        Student st;
        bool parsedNormal = tryParseInt(fields[0], 1, 999999, st.rollNo)
            && tryParseInt(fields[3], 1, 8, st.semester)
            && tryParseInt(fields[10], 0, 500, st.totalClasses)
            && tryParseInt(fields[11], 0, 500, st.attendedClasses);

        if (parsedNormal) {
            bool marksOk = true;
            for (int s = 0; s < MAX_SUBJECTS; s++) {
                if (!tryParseFloat(fields[4 + s], 0.0f, 100.0f, st.marks[s])) {
                    marksOk = false;
                    break;
                }
            }
            if (!marksOk) {
                cout << "[Warning] Skipping line " << lineNo << " (marks must be 0-100).\n";
                continue;
            }
        } else if (tryParseInt(fields[0], 1, 999999, st.rollNo)
                   && tryParseInt(fields[3], 1, 8, st.semester)
                   && tryParseInt(fields[4], 0, 500, st.attendedClasses)
                   && tryParseInt(fields[5], 0, 500, st.totalClasses)
                   && tryParseFloat(fields[6], 0.0f, 100.0f, st.marks[0])
                   && tryParseFloat(fields[7], 0.0f, 100.0f, st.marks[1])
                   && tryParseFloat(fields[8], 0.0f, 100.0f, st.marks[2])) {
            // Compatibility fallback for earlier 3-subject students.txt format
            float avg3 = (st.marks[0] + st.marks[1] + st.marks[2]) / 3.0f;
            st.marks[3] = avg3;
            st.marks[4] = avg3;
        } else {
            cout << "[Warning] Skipping line " << lineNo << " (invalid student format).\n";
            continue;
        }

        st.name = fields[1];
        st.department = fields[2];
        st.gpa = calculateGPA(st.marks, MAX_SUBJECTS);
        students[count++] = st;
    }
    inFile.close();
}

void loadAssignmentsFromFile(Assignment assignments[], int& count) {
    count = 0;
    ifstream inFile(ASSIGNMENTS_FILE.c_str());
    if (!inFile.is_open()) return;

    string line;
    while (getline(inFile, line) && count < MAX_ASSIGNMENTS) {
        if (trimString(line).empty()) continue;

        string fields[6];
        if (splitPipeFields(line, fields, 6) < 6) continue;

        Assignment a;
        if (!tryParseInt(fields[0], 1, 9999, a.id) ||
            !tryParseInt(fields[4], 1, 100, a.maxMarks)) {
            continue;
        }
        a.subject = fields[1];
        a.title = fields[2];
        a.dueDate = fields[3];
        a.status = fields[5];
        assignments[count++] = a;
    }
    inFile.close();
}

void loadSubmissionsFromFile(
    const Student students[], int studentCount,
    const Assignment assignments[], int assignmentCount,
    Submission submissions[], int& submissionCount
) {
    submissionCount = 0;
    ifstream inFile(SUBMISSIONS_FILE.c_str());
    if (!inFile.is_open()) return;

    string line;
    while (getline(inFile, line) && submissionCount < MAX_SUBMISSIONS) {
        if (trimString(line).empty()) continue;

        string fields[3];
        if (splitPipeFields(line, fields, 3) < 3) continue;

        Submission sub;
        if (!tryParseInt(fields[0], 1, 999999, sub.rollNo) ||
            !tryParseInt(fields[1], 1, 9999, sub.assignId) ||
            !tryParseFloat(fields[2], 0.0f, 100.0f, sub.score)) {
            continue;
        }

        if (findStudentIndexLinear(students, studentCount, sub.rollNo) != -1 &&
            findAssignmentIndex(assignments, assignmentCount, sub.assignId) != -1) {
            submissions[submissionCount++] = sub;
        }
    }
    inFile.close();
}

// ============================================================================
// HTML Rendering Functions
// ============================================================================
string buildStudentDetailCard(
    const Student& st,
    const Assignment assignments[], int assignmentCount,
    const Submission submissions[], int submissionCount
) {
    float attPct = calculateAttendancePercent(st.totalClasses, st.attendedClasses);
    AcademicStanding standing = getAcademicStanding(st.gpa);

    ostringstream oss;
    oss << "<div class='search-box'>"
        << "<h3>" << escapeHtml(st.name) << " (Roll No: " << st.rollNo << ")</h3>"
        << "<div class='detail-grid'>"
        << "<div><strong>Department:</strong> " << escapeHtml(st.department) << "</div>"
        << "<div><strong>Semester:</strong> " << st.semester << "</div>"
        << "<div><strong>GPA:</strong> " << formatDecimal(st.gpa, 2)
        << " <span class='badge " << standingBadgeClass(standing) << "'>"
        << standingToString(standing) << "</span></div>"
        << "<div><strong>Attendance:</strong> " << st.attendedClasses << "/" << st.totalClasses
        << " (" << formatDecimal(attPct, 1) << "%) - " << getEligibilityStatus(st.gpa, attPct) << "</div>"
        << "</div><div class='detail-grid' style='margin-top:10px;'>";

    for (int s = 0; s < MAX_SUBJECTS; s++) {
        oss << "<div><strong>" << SUBJECT_NAMES[s] << ":</strong> "
            << formatDecimal(st.marks[s], 1) << "/100</div>";
    }
    oss << "</div>";

    if (assignmentCount > 0) {
        oss << "<div style='margin-top:10px; font-size:0.88rem;'><strong>Assignments:</strong> ";
        for (int a = 0; a < assignmentCount; a++) {
            if (a > 0) oss << " &bull; ";
            oss << escapeHtml(assignments[a].title) << ": ";
            int subIdx = findSubmissionIndex(submissions, submissionCount, st.rollNo, assignments[a].id);
            if (subIdx != -1) {
                oss << formatDecimal(submissions[subIdx].score, 1) << "/" << assignments[a].maxMarks;
            } else {
                oss << "Pending";
            }
        }
        oss << "</div>";
    }
    oss << "</div>";
    return oss.str();
}

string renderDashboardPage(
    Student students[], int studentCount,
    const Assignment assignments[], int assignmentCount,
    const Submission submissions[], int submissionCount,
    const string& sortMode,
    const string& searchType,
    const string& searchQuery,
    const string& bannerMsg,
    const string& bannerType
) {
    string html = readTextFile("index.html");
    if (html.empty()) {
        return "<html><body><h1>Error: index.html not found in working directory.</h1></body></html>";
    }

    if (studentCount > 0) {
        if (sortMode == "gpa_desc") sortStudentsByGPA(students, studentCount, true);
        else if (sortMode == "gpa_asc") sortStudentsByGPA(students, studentCount, false);
        else if (sortMode == "roll_asc") sortStudentsByRollNo(students, studentCount);
        else if (sortMode == "name_asc") sortStudentsByName(students, studentCount);
    }

    // 1. Status Banner
    string bannerHtml = "";
    if (!bannerMsg.empty()) {
        string cls = "alert-info";
        if (bannerType == "success") cls = "alert-success";
        else if (bannerType == "error") cls = "alert-error";
        bannerHtml = "<div class='alert " + cls + "'>" + escapeHtml(bannerMsg) + "</div>";
    }

    // 2. Stats Cards
    float avgGpa = 0.0f, maxGpa = 0.0f;
    computeClassStats(students, studentCount, &avgGpa, &maxGpa);
    int lowAttCount = 0;
    for (int i = 0; i < studentCount; i++) {
        if (students[i].totalClasses > 0 &&
            calculateAttendancePercent(students[i].totalClasses, students[i].attendedClasses) < 75.0f) {
            lowAttCount++;
        }
    }

    ostringstream statsOss;
    statsOss << "<div class='stat-card'><div class='stat-label'>Total Students</div><div class='stat-value'>"
             << studentCount << "</div></div>"
             << "<div class='stat-card'><div class='stat-label'>Class Average GPA</div><div class='stat-value'>"
             << formatDecimal(avgGpa, 2) << "</div></div>"
             << "<div class='stat-card'><div class='stat-label'>Highest GPA</div><div class='stat-value'>"
             << formatDecimal(maxGpa, 2) << "</div></div>"
             << "<div class='stat-card'><div class='stat-label'>Teacher Assignments</div><div class='stat-value'>"
             << assignmentCount << "</div></div>"
             << "<div class='stat-card'><div class='stat-label'>Low Attendance (&lt;75%)</div><div class='stat-value'>"
             << lowAttCount << "</div></div>";

    // 3. Search Results
    string searchHtml = "";
    if (!trimString(searchQuery).empty()) {
        if (studentCount == 0) {
            searchHtml = "<div class='search-box'>No student records available to search.</div>";
        } else if (searchType == "roll") {
            int targetRoll = 0;
            if (!tryParseInt(searchQuery, 1, 999999, targetRoll)) {
                searchHtml = "<div class='search-box'>Please enter a valid numeric Roll Number (1-999999).</div>";
            } else {
                int foundIdx = searchStudent(students, studentCount, targetRoll);
                if (foundIdx != -1) {
                    searchHtml = buildStudentDetailCard(students[foundIdx], assignments, assignmentCount, submissions, submissionCount);
                } else {
                    searchHtml = "<div class='search-box'>No student found with Roll No "
                                 + intToStr(targetRoll) + " (Binary Search).</div>";
                }
            }
        } else {
            int matchIndices[MAX_STUDENTS];
            int matchCount = 0;
            searchStudent(students, studentCount, searchQuery, matchIndices, matchCount);
            for (int i = 0; i < matchCount; i++) {
                searchHtml += buildStudentDetailCard(students[matchIndices[i]], assignments, assignmentCount, submissions, submissionCount);
            }
            if (matchCount == 0) {
                searchHtml = "<div class='search-box'>No student found matching \""
                             + escapeHtml(searchQuery) + "\" (Linear Search).</div>";
            }
        }
    }

    // 4. Student Rows + Dropdown Options + Low Attendance + 2-D Dept Matrix
    int deptMatrix[NUM_DEPTS][3] = {0}; // 2-D array: 5 departments x 3 standing levels
    ostringstream studentRowsOss, studentOptsOss, lowAttOss, matrixOss;

    if (studentCount == 0) {
        studentRowsOss << "<tr><td colspan='9' class='empty-cell'>No students enrolled yet. Use the Add New Student form below.</td></tr>";
        studentOptsOss << "<option value=''>-- No students --</option>";
    } else {
        for (int i = 0; i < studentCount; i++) {
            const Student& st = students[i];
            float attPct = calculateAttendancePercent(st.totalClasses, st.attendedClasses);
            bool isLowAtt = (st.totalClasses > 0 && attPct < 75.0f);
            AcademicStanding standing = getAcademicStanding(st.gpa);

            // Populate 2-D array for Department x Standing summary
            for (int d = 0; d < NUM_DEPTS; d++) {
                if (toLowerString(st.department) == toLowerString(DEPT_NAMES[d])) {
                    int col = (standing == DEANS_LIST) ? 0 : (standing == GOOD_STANDING ? 1 : 2);
                    deptMatrix[d][col]++;
                    break;
                }
            }

            studentRowsOss << "<tr>"
                           << "<td><strong>" << st.rollNo << "</strong></td>"
                           << "<td>" << escapeHtml(st.name) << "</td>"
                           << "<td>" << escapeHtml(st.department) << "</td>"
                           << "<td>" << st.semester << "</td>"
                           << "<td>"
                           << formatDecimal(st.marks[0], 0) << " / "
                           << formatDecimal(st.marks[1], 0) << " / "
                           << formatDecimal(st.marks[2], 0) << " / "
                           << formatDecimal(st.marks[3], 0) << " / "
                           << formatDecimal(st.marks[4], 0)
                           << "</td>"
                           << "<td><strong>" << formatDecimal(st.gpa, 2) << "</strong></td>"
                           << "<td>" << st.attendedClasses << "/" << st.totalClasses
                           << " (" << formatDecimal(attPct, 0) << "%)"
                           << (isLowAtt ? " <span class='badge badge-warning'>Low</span>" : "")
                           << "</td>"
                           << "<td><span class='badge " << standingBadgeClass(standing) << "'>"
                           << standingToString(standing) << "</span></td>"
                           << "<td class='actions-cell'>"
                           << "<form class='inline-form' action='/quick-attendance' method='POST'>"
                           << "<input type='hidden' name='rollNo' value='" << st.rollNo << "'>"
                           << "<input type='hidden' name='present' value='1'>"
                           << "<button type='submit' class='btn btn-accent btn-sm'>+Present</button></form>"
                           << "<form class='inline-form' action='/quick-attendance' method='POST'>"
                           << "<input type='hidden' name='rollNo' value='" << st.rollNo << "'>"
                           << "<input type='hidden' name='present' value='0'>"
                           << "<button type='submit' class='btn btn-secondary btn-sm'>+Absent</button></form>"
                           << "<form class='inline-form' action='/delete-student' method='POST'>"
                           << "<input type='hidden' name='rollNo' value='" << st.rollNo << "'>"
                           << "<button type='submit' class='btn btn-danger btn-sm'>Delete</button></form>"
                           << "</td></tr>";

            studentOptsOss << "<option value='" << st.rollNo << "'>"
                           << st.rollNo << " - " << escapeHtml(st.name) << "</option>";

            if (isLowAtt) {
                lowAttOss << "<tr>"
                          << "<td>" << st.rollNo << "</td>"
                          << "<td>" << escapeHtml(st.name) << "</td>"
                          << "<td>" << escapeHtml(st.department) << "</td>"
                          << "<td>" << st.attendedClasses << " / " << st.totalClasses << "</td>"
                          << "<td><span class='badge badge-danger'>"
                          << formatDecimal(attPct, 1) << "%</span></td>"
                          << "</tr>";
            }
        }
    }

    if (lowAttCount == 0) {
        lowAttOss << "<tr><td colspan='5' class='empty-cell'>All students meet the 75% attendance requirement.</td></tr>";
    }

    for (int d = 0; d < NUM_DEPTS; d++) {
        int totalDept = deptMatrix[d][0] + deptMatrix[d][1] + deptMatrix[d][2];
        matrixOss << "<tr><td><strong>" << DEPT_NAMES[d] << "</strong></td>"
                  << "<td>" << deptMatrix[d][0] << "</td>"
                  << "<td>" << deptMatrix[d][1] << "</td>"
                  << "<td>" << deptMatrix[d][2] << "</td>"
                  << "<td><strong>" << totalDept << "</strong></td></tr>";
    }

    // 5. Assignment Rows + Options
    ostringstream assignRowsOss, assignOptsOss;
    if (assignmentCount == 0) {
        assignRowsOss << "<tr><td colspan='8' class='empty-cell'>No assignments given by teachers yet.</td></tr>";
        assignOptsOss << "<option value=''>-- No assignments --</option>";
    } else {
        for (int a = 0; a < assignmentCount; a++) {
            const Assignment& asg = assignments[a];
            int gradedCount = 0;
            for (int s = 0; s < submissionCount; s++) {
                if (submissions[s].assignId == asg.id) gradedCount++;
            }
            string statusCls = (asg.status == "Open") ? "badge-success" : "badge-danger";

            assignRowsOss << "<tr>"
                          << "<td><strong>" << asg.id << "</strong></td>"
                          << "<td>" << escapeHtml(asg.subject) << "</td>"
                          << "<td>" << escapeHtml(asg.title) << "</td>"
                          << "<td>" << escapeHtml(asg.dueDate) << "</td>"
                          << "<td>" << asg.maxMarks << "</td>"
                          << "<td><span class='badge " << statusCls << "'>"
                          << escapeHtml(asg.status) << "</span></td>"
                          << "<td>" << gradedCount << " / " << studentCount << "</td>"
                          << "<td class='actions-cell'>"
                          << "<form class='inline-form' action='/toggle-assignment' method='POST'>"
                          << "<input type='hidden' name='assignId' value='" << asg.id << "'>"
                          << "<button type='submit' class='btn btn-secondary btn-sm'>"
                          << (asg.status == "Open" ? "Close" : "Reopen") << "</button></form>"
                          << "<form class='inline-form' action='/delete-assignment' method='POST'>"
                          << "<input type='hidden' name='assignId' value='" << asg.id << "'>"
                          << "<button type='submit' class='btn btn-danger btn-sm'>Delete</button></form>"
                          << "</td></tr>";

            assignOptsOss << "<option value='" << asg.id << "'>"
                          << "[ID " << asg.id << "] " << escapeHtml(asg.subject)
                          << " - " << escapeHtml(asg.title)
                          << " (Max " << asg.maxMarks << ")</option>";
        }
    }

    replaceAll(html, "{{STATUS_BANNER}}", bannerHtml);
    replaceAll(html, "{{STATS_CARDS}}", statsOss.str());
    replaceAll(html, "{{SEARCH_RESULTS}}", searchHtml);
    replaceAll(html, "{{STUDENT_ROWS}}", studentRowsOss.str());
    replaceAll(html, "{{STUDENT_OPTIONS}}", studentOptsOss.str());
    replaceAll(html, "{{ATTENDANCE_ALERT_ROWS}}", lowAttOss.str());
    replaceAll(html, "{{DEPT_MATRIX_ROWS}}", matrixOss.str());
    replaceAll(html, "{{ASSIGNMENT_OPTIONS}}", assignOptsOss.str());
    replaceAll(html, "{{ASSIGNMENT_ROWS}}", assignRowsOss.str());

    return html;
}

// ============================================================================
// HTTP Response Helpers
// ============================================================================
void sendHttpResponse(SOCKET clientSocket, const string& statusLine,
                      const string& contentType, const string& body) {
    ostringstream oss;
    oss << "HTTP/1.1 " << statusLine << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.length() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    string response = oss.str();
    size_t totalSent = 0;
    do {
        int sent = send(clientSocket, response.c_str() + totalSent,
                        static_cast<int>(response.length() - totalSent), 0);
        if (sent <= 0) break;
        totalSent += static_cast<size_t>(sent);
    } while (totalSent < response.length());
}

void sendRedirect(SOCKET clientSocket, const string& msg, const string& type, const string& anchor) {
    string location = "/?msg=" + urlEncode(msg) + "&type=" + urlEncode(type) + anchor;
    ostringstream oss;
    oss << "HTTP/1.1 303 See Other\r\n"
        << "Location: " << location << "\r\n"
        << "Content-Length: 0\r\n"
        << "Connection: close\r\n\r\n";
    string response = oss.str();
    send(clientSocket, response.c_str(), static_cast<int>(response.length()), 0);
}

// ============================================================================
// Main Server Loop
// ============================================================================
int main() {
    setWorkingDirToExeFolder();

    Student* students = new Student[MAX_STUDENTS];
    Assignment* assignments = new Assignment[MAX_ASSIGNMENTS];
    Submission* submissions = new Submission[MAX_SUBMISSIONS];
    int studentCount = 0;
    int assignmentCount = 0;
    int submissionCount = 0;

    loadStudentsFromFile(students, studentCount);
    loadAssignmentsFromFile(assignments, assignmentCount);
    loadSubmissionsFromFile(students, studentCount, assignments, assignmentCount,
                            submissions, submissionCount);

    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        cout << "[Error] WSAStartup failed.\n";
        return 1;
    }

    // Bind dual-stack IPv6+IPv4 socket so BOTH localhost (::1) and 127.0.0.1 work
    SOCKET serverSocket = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
    bool boundOk = false;

    if (serverSocket != INVALID_SOCKET) {
        int opt = 1;
        int v6only = 0;
        setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
        setsockopt(serverSocket, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&v6only), sizeof(v6only));

        sockaddr_in6 addr6;
        memset(&addr6, 0, sizeof(addr6));
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = htons(PORT);

        if (bind(serverSocket, reinterpret_cast<sockaddr*>(&addr6), sizeof(addr6)) != SOCKET_ERROR) {
            boundOk = true;
        } else {
            closesocket(serverSocket);
            serverSocket = INVALID_SOCKET;
        }
    }

    if (!boundOk) {
        serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (serverSocket == INVALID_SOCKET) {
            cout << "[Error] Could not create socket.\n";
            WSACleanup();
            return 1;
        }
        int opt = 1;
        setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
        sockaddr_in serverAddr;
        memset(&serverAddr, 0, sizeof(serverAddr));
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);
        serverAddr.sin_port = htons(PORT);

        if (bind(serverSocket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR) {
            cout << "[Error] Could not bind to port " << PORT << ". Is another server running?\n";
            closesocket(serverSocket);
            WSACleanup();
            return 1;
        }
    }

    if (listen(serverSocket, 10) == SOCKET_ERROR) {
        cout << "[Error] Listen failed.\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    cout << "=========================================================\n";
    cout << " Student Management System - HTML/CSS Web Server Running\n";
    cout << " Open in browser: http://127.0.0.1:" << PORT << " (or http://localhost:" << PORT << ")\n";
    cout << " Loaded " << studentCount << " student(s) and "
         << assignmentCount << " assignment(s).\n";
    cout << " Press Ctrl+C in this window to stop the server.\n";
    cout << "=========================================================\n" << flush;

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket == INVALID_SOCKET) continue;

        string rawRequest;
        char buffer[4096];
        size_t headerEnd = string::npos;
        int contentLength = 0;

        while (true) {
            int bytes = recv(clientSocket, buffer, sizeof(buffer), 0);
            if (bytes <= 0) break;
            rawRequest.append(buffer, bytes);

            if (headerEnd == string::npos) {
                headerEnd = rawRequest.find("\r\n\r\n");
                if (headerEnd != string::npos) {
                    string lowerHeaders = toLowerString(rawRequest.substr(0, headerEnd));
                    size_t clPos = lowerHeaders.find("content-length:");
                    if (clPos != string::npos) {
                        size_t lineEnd = lowerHeaders.find("\r\n", clPos);
                        string clVal = trimString(lowerHeaders.substr(clPos + 15, lineEnd - (clPos + 15)));
                        if (!tryParseInt(clVal, 0, 1048576, contentLength)) {
                            contentLength = 0;
                        }
                    }
                }
            }

            if (headerEnd != string::npos) {
                size_t bodyLen = rawRequest.length() - (headerEnd + 4);
                if (static_cast<int>(bodyLen) >= contentLength) {
                    break;
                }
            }
        }

        if (rawRequest.empty()) {
            closesocket(clientSocket);
            continue;
        }

        size_t firstLineEnd = rawRequest.find("\r\n");
        string requestLine = (firstLineEnd == string::npos) ? rawRequest : rawRequest.substr(0, firstLineEnd);
        istringstream reqStream(requestLine);
        string method, fullTarget;
        reqStream >> method >> fullTarget;

        string path = fullTarget;
        string queryStr = "";
        size_t qPos = fullTarget.find('?');
        if (qPos != string::npos) {
            path = fullTarget.substr(0, qPos);
            queryStr = fullTarget.substr(qPos + 1);
        }

        string body = "";
        if (headerEnd != string::npos && rawRequest.length() > headerEnd + 4 && contentLength > 0) {
            body = rawRequest.substr(headerEnd + 4, static_cast<size_t>(contentLength));
        }

        FormParam params[MAX_PARAMS];
        int paramCount = 0;

        // Reload text files on page load or data change so manual file edits always show
        if ((method == "GET" && path == "/") || method == "POST") {
            loadStudentsFromFile(students, studentCount);
            loadAssignmentsFromFile(assignments, assignmentCount);
            loadSubmissionsFromFile(students, studentCount, assignments, assignmentCount,
                                    submissions, submissionCount);
        }

        if (method == "GET" && path == "/style.css") {
            string css = readTextFile("style.css");
            if (css.empty()) {
                sendHttpResponse(clientSocket, "404 Not Found", "text/plain", "style.css not found");
            } else {
                sendHttpResponse(clientSocket, "200 OK", "text/css; charset=utf-8", css);
            }
        } else if (method == "GET" && path == "/") {
            parseFormParams(queryStr, params, paramCount);
            string sortMode = getParam(params, paramCount, "sort");
            string searchType = getParam(params, paramCount, "searchType");
            string searchQuery = getParam(params, paramCount, "query");
            string msg = getParam(params, paramCount, "msg");
            string msgType = getParam(params, paramCount, "type");

            string page = renderDashboardPage(
                students, studentCount, assignments, assignmentCount,
                submissions, submissionCount,
                sortMode, searchType, searchQuery, msg, msgType
            );
            sendHttpResponse(clientSocket, "200 OK", "text/html; charset=utf-8", page);
        } else if (method == "POST" && path == "/add-student") {
            parseFormParams(body, params, paramCount);
            if (studentCount >= MAX_STUDENTS) {
                sendRedirect(clientSocket, "Maximum limit of 600 students reached.", "error", "#add-student");
            } else {
                Student st;
                string name = sanitizePipe(getParam(params, paramCount, "name"));
                string dept = sanitizePipe(getParam(params, paramCount, "department"));

                bool valid = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, st.rollNo)
                    && !name.empty() && !dept.empty()
                    && tryParseInt(getParam(params, paramCount, "semester"), 1, 8, st.semester)
                    && tryParseInt(getParam(params, paramCount, "totalClasses"), 0, 500, st.totalClasses)
                    && tryParseInt(getParam(params, paramCount, "attendedClasses"), 0, st.totalClasses, st.attendedClasses);

                for (int s = 0; s < MAX_SUBJECTS && valid; s++) {
                    valid = tryParseFloat(getParam(params, paramCount, "m" + intToStr(s)), 0.0f, 100.0f, st.marks[s]);
                }

                if (!valid) {
                    sendRedirect(clientSocket, "Invalid student fields (check Roll No, marks 0-100, or attended <= total).", "error", "#add-student");
                } else if (findStudentIndexLinear(students, studentCount, st.rollNo) != -1) {
                    sendRedirect(clientSocket, "Roll Number " + intToStr(st.rollNo) + " already exists.", "error", "#add-student");
                } else {
                    st.name = name;
                    st.department = dept;
                    st.gpa = calculateGPA(st.marks, MAX_SUBJECTS);
                    students[studentCount++] = st;

                    saveStudentsToFile(students, studentCount);
                    sendRedirect(clientSocket, "Student " + name + " added (GPA " + formatDecimal(st.gpa, 2) + ").", "success", "#students-section");
                }
            }
        } else if (method == "POST" && path == "/update-student") {
            parseFormParams(body, params, paramCount);
            int rNo = 0, sem = 1;
            string name = sanitizePipe(getParam(params, paramCount, "name"));
            string dept = sanitizePipe(getParam(params, paramCount, "department"));
            bool valid = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo)
                && !name.empty() && !dept.empty()
                && tryParseInt(getParam(params, paramCount, "semester"), 1, 8, sem);
            int idx = valid ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            if (idx == -1) {
                sendRedirect(clientSocket, "Could not update student: invalid fields or roll number.", "error", "#add-student");
            } else {
                students[idx].name = name;
                students[idx].department = dept;
                students[idx].semester = sem;
                saveStudentsToFile(students, studentCount);
                sendRedirect(clientSocket, "Updated profile for Roll No " + intToStr(rNo) + ".", "success", "#students-section");
            }
        } else if (method == "POST" && path == "/update-marks") {
            parseFormParams(body, params, paramCount);
            int rNo = 0;
            float newMarks[MAX_SUBJECTS];
            bool valid = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo);
            for (int s = 0; s < MAX_SUBJECTS && valid; s++) {
                valid = tryParseFloat(getParam(params, paramCount, "m" + intToStr(s)), 0.0f, 100.0f, newMarks[s]);
            }
            int idx = valid ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            if (idx == -1) {
                sendRedirect(clientSocket, "Could not update marks: invalid student or marks.", "error", "#add-student");
            } else {
                for (int s = 0; s < MAX_SUBJECTS; s++) {
                    students[idx].marks[s] = newMarks[s];
                }
                students[idx].gpa = calculateGPA(students[idx].marks, MAX_SUBJECTS);
                saveStudentsToFile(students, studentCount);
                sendRedirect(clientSocket, "Updated marks for " + students[idx].name + " (New GPA: " + formatDecimal(students[idx].gpa, 2) + ").", "success", "#students-section");
            }
        } else if (method == "POST" && path == "/update-attendance") {
            parseFormParams(body, params, paramCount);
            int rNo = 0, totCls = 0, attCls = 0;
            bool valid = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo)
                && tryParseInt(getParam(params, paramCount, "totalClasses"), 0, 500, totCls)
                && tryParseInt(getParam(params, paramCount, "attendedClasses"), 0, totCls, attCls);
            int idx = valid ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            if (idx == -1) {
                sendRedirect(clientSocket, "Invalid attendance values (attended must be <= total).", "error", "#attendance-section");
            } else {
                students[idx].totalClasses = totCls;
                students[idx].attendedClasses = attCls;
                saveStudentsToFile(students, studentCount);
                sendRedirect(clientSocket, "Attendance updated for " + students[idx].name + ".", "success", "#students-section");
            }
        } else if (method == "POST" && path == "/quick-attendance") {
            parseFormParams(body, params, paramCount);
            int rNo = 0, present = 0;
            bool valid = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo)
                && tryParseInt(getParam(params, paramCount, "present"), 0, 1, present);
            int idx = valid ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            if (idx == -1) {
                sendRedirect(clientSocket, "Student not found for attendance.", "error", "#students-section");
            } else {
                students[idx].totalClasses++;
                if (present == 1) students[idx].attendedClasses++;
                saveStudentsToFile(students, studentCount);
                sendRedirect(clientSocket, string(present == 1 ? "Marked Present" : "Marked Absent") + " for " + students[idx].name + ".", "success", "#students-section");
            }
        } else if (method == "POST" && path == "/delete-student") {
            parseFormParams(body, params, paramCount);
            int rNo = 0;
            int idx = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo)
                ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            if (idx == -1) {
                sendRedirect(clientSocket, "Student not found.", "error", "#students-section");
            } else {
                string deletedName = students[idx].name;
                // Shift array elements left to delete student (no vectors)
                for (int i = idx; i < studentCount - 1; i++) {
                    students[i] = students[i + 1];
                }
                studentCount--;

                // Remove matching submissions by shifting array left
                for (int i = submissionCount - 1; i >= 0; i--) {
                    if (submissions[i].rollNo == rNo) {
                        for (int k = i; k < submissionCount - 1; k++) {
                            submissions[k] = submissions[k + 1];
                        }
                        submissionCount--;
                    }
                }

                saveStudentsToFile(students, studentCount);
                saveSubmissionsToFile(submissions, submissionCount);
                sendRedirect(clientSocket, "Deleted student " + deletedName + ".", "info", "#students-section");
            }
        } else if (method == "POST" && path == "/add-assignment") {
            parseFormParams(body, params, paramCount);
            if (assignmentCount >= MAX_ASSIGNMENTS) {
                sendRedirect(clientSocket, "Maximum limit of assignments reached.", "error", "#assignments-section");
            } else {
                Assignment asg;
                asg.subject = sanitizePipe(getParam(params, paramCount, "subject"));
                asg.title = sanitizePipe(getParam(params, paramCount, "title"));
                asg.dueDate = sanitizePipe(getParam(params, paramCount, "dueDate"));
                asg.status = "Open";

                bool valid = tryParseInt(getParam(params, paramCount, "assignId"), 1, 9999, asg.id)
                    && tryParseInt(getParam(params, paramCount, "maxMarks"), 1, 100, asg.maxMarks)
                    && !asg.subject.empty() && !asg.title.empty() && !asg.dueDate.empty();

                if (!valid) {
                    sendRedirect(clientSocket, "Invalid assignment fields.", "error", "#assignments-section");
                } else if (findAssignmentIndex(assignments, assignmentCount, asg.id) != -1) {
                    sendRedirect(clientSocket, "Assignment ID " + intToStr(asg.id) + " already exists.", "error", "#assignments-section");
                } else {
                    assignments[assignmentCount++] = asg;
                    saveAssignmentsToFile(assignments, assignmentCount);
                    sendRedirect(clientSocket, "Assignment '" + asg.title + "' posted by teacher.", "success", "#assignments-section");
                }
            }
        } else if (method == "POST" && path == "/grade-assignment") {
            parseFormParams(body, params, paramCount);
            int aId = 0, rNo = 0;
            int aIdx = tryParseInt(getParam(params, paramCount, "assignId"), 1, 9999, aId)
                ? findAssignmentIndex(assignments, assignmentCount, aId) : -1;
            int sIdx = tryParseInt(getParam(params, paramCount, "rollNo"), 1, 999999, rNo)
                ? findStudentIndexLinear(students, studentCount, rNo) : -1;
            float score = 0.0f;
            bool validScore = (aIdx != -1)
                && tryParseFloat(getParam(params, paramCount, "score"), 0.0f,
                                 static_cast<float>(assignments[aIdx].maxMarks), score);

            if (aIdx == -1 || sIdx == -1 || !validScore) {
                sendRedirect(clientSocket, "Invalid assignment grade (must be 0 to max marks).", "error", "#assignments-section");
            } else {
                int subIdx = findSubmissionIndex(submissions, submissionCount, rNo, aId);
                if (subIdx != -1) {
                    submissions[subIdx].score = score;
                } else if (submissionCount < MAX_SUBMISSIONS) {
                    Submission sub;
                    sub.rollNo = rNo;
                    sub.assignId = aId;
                    sub.score = score;
                    submissions[submissionCount++] = sub;
                }
                saveSubmissionsToFile(submissions, submissionCount);
                sendRedirect(clientSocket, "Recorded " + formatDecimal(score, 1) + "/" + intToStr(assignments[aIdx].maxMarks) + " for " + students[sIdx].name + ".", "success", "#assignments-section");
            }
        } else if (method == "POST" && path == "/toggle-assignment") {
            parseFormParams(body, params, paramCount);
            int aId = 0;
            int aIdx = tryParseInt(getParam(params, paramCount, "assignId"), 1, 9999, aId)
                ? findAssignmentIndex(assignments, assignmentCount, aId) : -1;
            if (aIdx == -1) {
                sendRedirect(clientSocket, "Assignment not found.", "error", "#assignments-section");
            } else {
                assignments[aIdx].status = (assignments[aIdx].status == "Open") ? "Closed" : "Open";
                saveAssignmentsToFile(assignments, assignmentCount);
                sendRedirect(clientSocket, "Assignment status changed to " + assignments[aIdx].status + ".", "info", "#assignments-section");
            }
        } else if (method == "POST" && path == "/delete-assignment") {
            parseFormParams(body, params, paramCount);
            int aId = 0;
            int aIdx = tryParseInt(getParam(params, paramCount, "assignId"), 1, 9999, aId)
                ? findAssignmentIndex(assignments, assignmentCount, aId) : -1;
            if (aIdx == -1) {
                sendRedirect(clientSocket, "Assignment not found.", "error", "#assignments-section");
            } else {
                string deletedTitle = assignments[aIdx].title;
                for (int i = aIdx; i < assignmentCount - 1; i++) {
                    assignments[i] = assignments[i + 1];
                }
                assignmentCount--;

                for (int i = submissionCount - 1; i >= 0; i--) {
                    if (submissions[i].assignId == aId) {
                        for (int k = i; k < submissionCount - 1; k++) {
                            submissions[k] = submissions[k + 1];
                        }
                        submissionCount--;
                    }
                }

                saveAssignmentsToFile(assignments, assignmentCount);
                saveSubmissionsToFile(submissions, submissionCount);
                sendRedirect(clientSocket, "Deleted assignment '" + deletedTitle + "'.", "info", "#assignments-section");
            }
        } else {
            sendHttpResponse(clientSocket, "404 Not Found", "text/plain", "404 - Route Not Found");
        }

        closesocket(clientSocket);
    }

    delete[] students;
    delete[] assignments;
    delete[] submissions;
    closesocket(serverSocket);
    WSACleanup();
    return 0;
}
