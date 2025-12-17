#include <windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <cstring>
#include <conio.h>

using namespace std;

struct SharedFileHeader {
    size_t buffer_size;
    size_t read_index;
    size_t write_index;
};

const size_t MAX_MESSAGE_LENGTH = 20;
const wchar_t* const SEM_EMPTY_NAME = L"MyFileQueue_EmptySem";
const wchar_t* const SEM_FULL_NAME = L"MyFileQueue_FullSem";
const wchar_t* const SEM_MUTEX_NAME = L"MyFileQueue_Mutex";
const wchar_t* const FILE_MAPPING_NAME = L"MyFileQueue_FileMapping";

int main() {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);

    cout << "=== PROCESS RECEIVER ===" << endl;

    string filename;
    size_t record_count;

    cout << "Enter binary filename: ";
    getline(cin, filename);
    cout << "Enter number of records in buffer: ";
    cin >> record_count;
    cin.ignore();

    if (record_count == 0) {
        cerr << "Record count must be > 0." << endl;
        return 1;
    }

    wstring wfilename(filename.begin(), filename.end());

    HANDLE hFile = CreateFile(
        wfilename.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        cerr << "Failed to create file." << endl;
        return 1;
    }

    size_t file_size = sizeof(SharedFileHeader) + record_count * (MAX_MESSAGE_LENGTH + 1);

    SetFilePointer(hFile, (LONG)file_size, NULL, FILE_BEGIN);
    SetEndOfFile(hFile);

    HANDLE hMapFile = CreateFileMapping(
        hFile,
        NULL,
        PAGE_READWRITE,
        0,
        0,
        FILE_MAPPING_NAME
    );

    if (hMapFile == NULL) {
        cerr << "Failed to create file mapping." << endl;
        CloseHandle(hFile);
        return 1;
    }

    LPVOID pFileMem = MapViewOfFile(
        hMapFile,
        FILE_MAP_ALL_ACCESS,
        0,
        0,
        file_size
    );

    if (pFileMem == NULL) {
        cerr << "Failed to map view of file." << endl;
        CloseHandle(hMapFile);
        CloseHandle(hFile);
        return 1;
    }

    SharedFileHeader* pHeader = (SharedFileHeader*)pFileMem;
    pHeader->buffer_size = record_count;
    pHeader->read_index = 0;
    pHeader->write_index = 0;

    char* message_buffer = (char*)(pHeader + 1);
    memset(message_buffer, 0, record_count * (MAX_MESSAGE_LENGTH + 1));

    HANDLE hSemEmpty = CreateSemaphore(NULL, (LONG)record_count, (LONG)record_count, SEM_EMPTY_NAME);
    HANDLE hSemFull = CreateSemaphore(NULL, 0, (LONG)record_count, SEM_FULL_NAME);
    HANDLE hMutex = CreateMutex(NULL, FALSE, SEM_MUTEX_NAME);

    if (hSemEmpty == NULL || hSemFull == NULL || hMutex == NULL) {
        cerr << "Failed to create synchronization objects." << endl;
        return 1;
    }

    cout << "Binary file and synchronization objects created successfully." << endl;

    int sender_count;
    cout << "Enter number of Sender processes: ";
    cin >> sender_count;
    cin.ignore();

    if (sender_count < 1) sender_count = 1;

    vector<STARTUPINFO> si(sender_count);
    vector<PROCESS_INFORMATION> pi(sender_count);
    string command_line_base = "Sender.exe \"" + filename + "\"";

    for (int i = 0; i < sender_count; ++i) {
        ZeroMemory(&si[i], sizeof(STARTUPINFO));
        si[i].cb = sizeof(STARTUPINFO);
        ZeroMemory(&pi[i], sizeof(PROCESS_INFORMATION));

        string cmd = "Sender.exe \"" + filename + "\"";
        wstring wcmd(cmd.begin(), cmd.end());

        if (!CreateProcessW(
            NULL,
            const_cast<wchar_t*>(wcmd.c_str()),
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &si[i],
            &pi[i]
        )) {
            cerr << "Failed to start Sender process." << endl;
        }
        else {
            cout << "Started Sender process." << endl;
        }
    }

    cout << "\nCommands:" << endl;
    cout << "  'r' - read message from queue" << endl;
    cout << "  'q' - quit" << endl;

    bool running = true;
    while (running) {
        cout << "\nEnter command: ";
        char command = _getch();
        cout << command << endl;

        switch (command) {
        case 'r':
        case 'R': {
            DWORD wait_result = WaitForSingleObject(hSemFull, INFINITE);
            if (wait_result != WAIT_OBJECT_0) {
                cerr << "Wait for full semaphore failed." << endl;
                break;
            }

            wait_result = WaitForSingleObject(hMutex, INFINITE);
            if (wait_result != WAIT_OBJECT_0) {
                cerr << "Wait for mutex failed." << endl;
                ReleaseSemaphore(hSemFull, 1, NULL);
                break;
            }

            char* current_message = message_buffer + (pHeader->read_index * (MAX_MESSAGE_LENGTH + 1));
            cout << "Received message: " << current_message << endl;

            memset(current_message, 0, MAX_MESSAGE_LENGTH + 1);
            pHeader->read_index = (pHeader->read_index + 1) % pHeader->buffer_size;

            ReleaseMutex(hMutex);
            ReleaseSemaphore(hSemEmpty, 1, NULL);
            break;
        }
        case 'q':
        case 'Q':
            running = false;
            cout << "Shutting down Receiver..." << endl;
            break;
        default:
            cout << "Unknown command." << endl;
            break;
        }
    }

    cout << "Terminating Sender processes..." << endl;
    for (int i = 0; i < sender_count; ++i) {
        if (pi[i].hProcess) {
            TerminateProcess(pi[i].hProcess, 0);
            WaitForSingleObject(pi[i].hProcess, 5000);
            CloseHandle(pi[i].hProcess);
            CloseHandle(pi[i].hThread);
        }
    }

    UnmapViewOfFile(pFileMem);
    CloseHandle(hMapFile);
    CloseHandle(hFile);
    CloseHandle(hSemEmpty);
    CloseHandle(hSemFull);
    CloseHandle(hMutex);

    cout << "Receiver finished." << endl;
    return 0;
}