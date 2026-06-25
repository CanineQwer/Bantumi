/*
 * КАЛАХ / BANTUMI — КЛИЕНТ (Windows, Winsock2)
 * Правила как в Nokia 3310 Bantumi: 6 лунок, по 4 камня, свой калах справа.
 *
 * Компиляция (MinGW): g++ -std=c++17 -O2 -o client.exe kalah_client.cpp -lws2_32
 * Компиляция (MSVC):  cl /EHsc /O2 kalah_client.cpp ws2_32.lib
 * Запуск: client.exe [адрес] [порт]
 */

#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS

#include <iostream>
#include <string>
#include <sstream>
#include <iomanip>
#include <cctype>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

static const int PITS = 6;
static const int DEFAULT_PORT = 12345;

namespace C {
  const char* R   = "\033[0m";
  const char* B   = "\033[1m";
  const char* RED = "\033[31m";
  const char* GRN = "\033[32m";
  const char* YEL = "\033[33m";
  const char* CYN = "\033[36m";
  const char* GRY = "\033[90m";
  const char* WHT = "\033[97m";
  const char* MAG = "\033[35m";
}

struct State {
  int pits[2][PITS] = {};
  int store[2] = {};
  int turn = 1;
  bool valid = false;
};

static void enableVT() {
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD m = 0;
  GetConsoleMode(h, &m);
  SetConsoleMode(h, m | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

bool sendLine(SOCKET fd, const std::string& msg) {
  std::string out = msg + "\n";
  int sent = 0;
  while (sent < (int)out.size()) {
    int n = send(fd, out.c_str() + sent, (int)(out.size() - sent), 0);
    if (n <= 0) return false;
    sent += n;
  }
  return true;
}

bool recvLine(SOCKET fd, std::string& line) {
  line.clear();
  char ch;
  while (true) {
    int n = recv(fd, &ch, 1, 0);
    if (n <= 0) return false;
    if (ch == '\n') break;
    if (ch != '\r') line += ch;
  }
  return true;
}

void printSep() {
  std::cout << C::GRY
            << "  ═══════════════════════════════════════════════════\n"
            << C::R;
}

void printStone(int n) {
  if (n == 0) std::cout << C::GRY;
  else if (n >= 10) std::cout << C::MAG << C::B;
  else std::cout << C::YEL << C::B;
  std::cout << std::setw(2) << n << C::R;
}

void printStore(int n) {
  std::cout << C::CYN << C::B << std::setw(2) << n << C::R;
}

bool parseState(std::istringstream& iss, State& st) {
  for (int i = 0; i < PITS; ++i)
    if (!(iss >> st.pits[0][i])) return false;
  if (!(iss >> st.store[0])) return false;
  for (int i = 0; i < PITS; ++i)
    if (!(iss >> st.pits[1][i])) return false;
  if (!(iss >> st.store[1])) return false;
  if (!(iss >> st.turn)) return false;
  st.valid = true;
  return true;
}

void printBoard(const State& st, int myNum) {
  if (!st.valid || myNum == 0) return;

  int me = myNum - 1;
  int opp = 1 - me;

  std::cout << "\033[2J\033[H";
  printSep();
  std::cout << C::B << C::WHT
            << "        КАЛАХ / BANTUMI  |  Вы: Игрок " << myNum
            << "  |  Ход: Игрок " << st.turn << "\n"
            << C::R;
  printSep();

  std::cout << "           " << C::GRY << "6    5    4    3    2    1" << C::R << "\n";
  std::cout << C::B << "  Противник " << C::R << " ";
  for (int i = PITS - 1; i >= 0; --i) {
    std::cout << "[";
    printStone(st.pits[opp][i]);
    std::cout << "] ";
  }
  std::cout << "\n";

  std::cout << "  ";
  printStore(st.store[opp]);
  std::cout << "  ┌──────────────────────────────┐  ";
  printStore(st.store[me]);
  std::cout << "\n";

  std::cout << C::B << "  Ваши      " << C::R << " ";
  for (int i = 0; i < PITS; ++i) {
    std::cout << "[";
    printStone(st.pits[me][i]);
    std::cout << "] ";
  }
  std::cout << "\n";
  std::cout << "           " << C::GRY << "1    2    3    4    5    6" << C::R << "\n";

  printSep();
  std::cout << "  " << C::CYN << "Калах" << C::R << " — большая лунка со счётом. "
            << "Выберите свою нижнюю лунку 1..6.\n\n";
}

void printRules() {
  std::cout << C::GRY;
  std::cout << "  Правила: последний камень в свой калах — ещё ход;\n";
  std::cout << "  последний камень в свою пустую лунку — захват противоположной.\n\n";
  std::cout << C::R;
}

bool readMove(int& pit) {
  while (true) {
    std::cout << C::B << "  Ваш ход" << C::R << " (лунка 1-6): ";
    std::string inp;
    if (!std::getline(std::cin, inp)) return false;

    std::istringstream iss(inp);
    if (iss >> pit && pit >= 1 && pit <= PITS)
      return true;

    std::cout << C::RED << "  Неверный ввод. Нужно число от 1 до 6.\n" << C::R;
  }
}

int main(int argc, char* argv[]) {
  enableVT();

  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    std::cerr << "WSAStartup failed" << std::endl;
    return 1;
  }

  const char* host = "127.0.0.1";
  int port = DEFAULT_PORT;
  if (argc > 1) host = argv[1];
  if (argc > 2) port = std::stoi(argv[2]);

  std::cout << "\033[2J\033[H";
  std::cout << C::B << C::CYN;
  std::cout << R"(
  ╔══════════════════════════════════════════╗
  ║          К А Л А Х  /  B A N T U M I    ║
  ╚══════════════════════════════════════════╝
)" << C::R;
  printRules();
  std::cout << "  Подключение к серверу " << host << ":" << port << "...\n\n";

  SOCKET fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd == INVALID_SOCKET) {
    std::cerr << "socket() failed: " << WSAGetLastError() << std::endl;
    WSACleanup();
    return 1;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  inet_pton(AF_INET, host, &addr.sin_addr);

  if (connect(fd, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
    std::cerr << "connect() failed: " << WSAGetLastError() << std::endl;
    closesocket(fd);
    WSACleanup();
    return 1;
  }

  std::cout << C::GRN << "  Подключено!\n" << C::R;

  int myNum = 0;
  State state;
  std::string line;

  while (recvLine(fd, line)) {
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;

    if (cmd == "WAIT") {
      std::string rest;
      std::getline(iss, rest);
      std::cout << C::GRY << "  [Сервер]" << rest << "\n" << C::R;
    }
    else if (cmd == "START") {
      iss >> myNum;
      std::cout << C::B << C::WHT << "\n  Игра началась! Вы — Игрок "
                << myNum << "\n" << C::R;
    }
    else if (cmd == "STATE") {
      parseState(iss, state);
      printBoard(state, myNum);
    }
    else if (cmd == "YOUR_TURN") {
      int pit;
      if (!readMove(pit)) break;
      sendLine(fd, "MOVE " + std::to_string(pit));
    }
    else if (cmd == "MOVE_RESULT") {
      int pit, again, capture, captured;
      iss >> pit >> again >> capture >> captured;
      std::cout << "\n  Вы сходили из лунки " << C::B << pit << C::R << ". ";
      if (capture)
        std::cout << C::GRN << "Захват: +" << captured << " камней. " << C::R;
      if (again)
        std::cout << C::YEL << "Последний камень в калах — ещё ход!" << C::R;
      std::cout << "\n";
      Sleep(650);
    }
    else if (cmd == "OPP_MOVE") {
      int player, pit, again, capture, captured;
      iss >> player >> pit >> again >> capture >> captured;
      std::cout << "\n  " << C::MAG << "Противник сходил из лунки "
                << pit << "." << C::R << " ";
      if (capture)
        std::cout << C::GRN << "Захватил " << captured << " камней. " << C::R;
      if (again)
        std::cout << C::YEL << "Он ходит ещё раз." << C::R;
      std::cout << "\n";
      Sleep(650);
    }
    else if (cmd == "WIN") {
      printBoard(state, myNum);
      std::cout << C::GRN << C::B;
      std::cout << "\n  ╔══════════════════════════════════════╗\n";
      std::cout << "  ║             ВЫ ПОБЕДИЛИ!            ║\n";
      std::cout << "  ╚══════════════════════════════════════╝\n";
      std::cout << C::R << "\n";
      break;
    }
    else if (cmd == "LOSE") {
      printBoard(state, myNum);
      std::cout << C::RED << C::B;
      std::cout << "\n  ╔══════════════════════════════════════╗\n";
      std::cout << "  ║             ВЫ ПРОИГРАЛИ            ║\n";
      std::cout << "  ╚══════════════════════════════════════╝\n";
      std::cout << C::R << "\n";
      break;
    }
    else if (cmd == "DRAW") {
      printBoard(state, myNum);
      std::cout << C::YEL << C::B << "\n  Ничья!\n\n" << C::R;
      break;
    }
    else if (cmd == "ERROR") {
      std::string err;
      std::getline(iss, err);
      std::cout << C::RED << "  Ошибка:" << err << "\n" << C::R;
    }
    else if (cmd == "OPPONENT_DISCONNECTED") {
      std::cout << C::YEL << "\n  Противник отключился. Игра прервана.\n" << C::R;
      break;
    }
  }

  closesocket(fd);
  WSACleanup();
  std::cout << "  Соединение закрыто.\n";
  return 0;
}
