@echo off
echo Compiling HTTP Server...
g++ -std=c++11 -o http_server.exe http_server.cpp -lws2_32

if %ERRORLEVEL% EQU 0 (
    echo Compilation successful!
    echo You can run the server with: http_server.exe
) else (
    echo Compilation failed!
    echo Please make sure you have g++ installed and in your PATH
)
pause