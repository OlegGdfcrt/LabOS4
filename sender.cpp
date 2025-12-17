#include <windows.h>
#include <iostream>
#include <string>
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

int main(int argc, char* argv[]) {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);

    cout << "=== PROCESS SENDER ===" << endl;

    if (argc < 2) {
        cerr << "Usage: Sender.exe <filename>" << endl;
        return 1;
    }

    string filename = argv[1];
    cout << "Using file: " << filename << endl;

    wstring wfilename(filename.begin(), filename.end());

    HANDLE hFile = CreateFile(
        wfilename.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        cerr << "Failed to open file." << endl;
        return 1;
    }

    HANDLE hMapFile = OpenFileMapping(
        FILE_MAP_ALL_ACCESS,
        FALSE,
        FILE_MAPPING_NAME
    );

    if (hMapFile == NULL) {
        cerr << "Failed to open file mapping." << endl;
        CloseHandle(hFile);
        return 1;
    }

    LPVOID pFileMem = MapViewOfFile(
        hMapFile,
        FILE_MAP_ALL_ACCESS,
        0,
        0,
        0
    );

    if (pFileMem == NULL) {
        cerr << "Failed to map view of file." << endl;
        CloseHandle(hMapFile);
        CloseHandle(hFile);
        return 1;
    }

    SharedFileHeader* pHeader = (SharedFileHeader*)pFileMem;
    char* message_buffer = (char*)(pHeader + 1);

    HANDLE hSemEmpty = OpenSemaphore(SEMAPHORE_ALL_ACCESS, FALSE, SEM_EMPTY_NAME);
    HANDLE hSemFull = OpenSemaphore(SEMAPHORE_ALL_ACCESS, FALSE, SEM_FULL_NAME);
    HANDLE hMutex = OpenMutex(MUTEX_ALL_ACCESS, FALSE, SEM_MUTEX_NAME);

    if (hSemEmpty == NULL || hSemFull == NULL || hMutex == NULL) {
        cerr << "Failed to open synchronization objects." << endl;
        return 1;
    }

    cout << "Successfully connected to Receiver." << endl;

    cout << "\nCommands:" << endl;
    cout << "  'w' - write message to queue" << endl;
    cout << "  'q' - quit" << endl;

    bool running = true;
    while (running) {
        cout << "\nEnter command: ";
        char command = _getch();
        cout << command << endl;

        switch (command) {
        case 'w':
        case 'W': {
            string user_message;
            cout << "Enter message (max " << MAX_MESSAGE_LENGTH << " chars): ";
            getline(cin, user_message);

            if (user_message.length() > MAX_MESSAGE_LENGTH) {
                user_message.resize(MAX_MESSAGE_LENGTH);
            }

            DWORD wait_result = WaitForSingleObject(hSemEmpty, INFINITE);
            if (wait_result != WAIT_OBJECT_0) {
                cerr << "Wait for empty semaphore failed." << endl;
                break;
            }

            wait_result = WaitForSingleObject(hMutex, INFINITE);
            if (wait_result != WAIT_OBJECT_0) {
                cerr << "Wait for mutex failed." << endl;
                ReleaseSemaphore(hSemEmpty, 1, NULL);
                break;
            }

            char* current_cell = message_buffer + (pHeader->write_index * (MAX_MESSAGE_LENGTH + 1));
            strcpy_s(current_cell, MAX_MESSAGE_LENGTH + 1, user_message.c_str());
            cout << "Message sent: " << user_message << endl;

            pHeader->write_index = (pHeader->write_index + 1) % pHeader->buffer_size;

            ReleaseMutex(hMutex);
            ReleaseSemaphore(hSemFull, 1, NULL);
            break;
        }
        case 'q':
        case 'Q':
            running = false;
            cout << "Shutting down Sender..." << endl;
            break;
        default:
            cout << "Unknown command." << endl;
            break;
        }
    }

    UnmapViewOfFile(pFileMem);
    CloseHandle(hMapFile);
    CloseHandle(hFile);
    CloseHandle(hSemEmpty);
    CloseHandle(hSemFull);
    CloseHandle(hMutex);

    cout << "Sender finished." << endl;
    return 0;
}