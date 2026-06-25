# Описание

Выберу относительно редкую игру чтобы не повторяться.
Манкала(Калах).
Это была крутая игра из легендарной Nokia_3310.
Там она называлась Bantumi.
Советую минут 10 поиграть на рандомных серверах, занимательная штука.

Например вот тут против бота без регистрации.

https://bantumi.hu/

# Компиляция

Открыть Visual Studio Developer PowerShell

cd C:\git\Bantumi
cl /EHsc /std:c++17 /O2 kalah_server.cpp ws2_32.lib /Fe:server.exe
cl /EHsc /std:c++17 /O2 kalah_client.cpp ws2_32.lib /Fe:client.exe

# Запуск

В одном powershell запускаем сервер

cd C:\git\Bantumi
.\server.exe 12345

В двух powerhell запускаем клиентов

cd C:\git\Bantumi
.\client.exe 127.0.0.1 12345

# Игра

Ходы осуществляются просто вводом цифр от 1 до 6.

# P.S.

От русского языка я ушел чтобы не мучиться с кодировками.
Можешь взять и с русским языком в истории.