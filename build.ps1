# RailReserve PowerShell Build Script (Windows + MinGW GCC)
Write-Host "Building RailReserve C11 DSA Backend..." -ForegroundColor Cyan

gcc -std=c11 -O2 -Wall -Wextra backend/server.c backend/dsa.c -o RailReserve.exe -lws2_32
if ($LASTEXITCODE -ne 0) {
    Write-Host "Server build failed. Make sure MinGW GCC is installed and in PATH." -ForegroundColor Red
    exit 1
}

gcc -std=c11 -O2 -Wall -Wextra backend/cli.c backend/dsa.c -o RailReserveCLI.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "CLI build failed." -ForegroundColor Red
    exit 1
}

Write-Host "Build successful!" -ForegroundColor Green
Write-Host "Run web server:  .\RailReserve.exe" -ForegroundColor Yellow
Write-Host "Run console CLI: .\RailReserveCLI.exe" -ForegroundColor Yellow
