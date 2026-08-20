#include <opencv2/opencv.hpp>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <chrono>
#include <string>
#include <iostream>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

#define TIMER_ID 1
#define IDI_ICON1 101

const int CHECK_X = 5;
const int CHECK_Y = 52;
// RGB(119 204 21)
const cv::Vec4b TARGET_COLOR(21, 204, 119, 255); // BGRA
const int COLOR_TOLERANCE = 20;


auto startTime = std::chrono::steady_clock::now();
bool isRunning = false;
std::chrono::milliseconds elapsedBeforePause(0);

int screenWidth = GetSystemMetrics(SM_CXSCREEN);
int screenHeight = GetSystemMetrics(SM_CYSCREEN);

// ==========================================
// КЛАСС ЗАХВАТА ЭКРАНА DXGI
// ==========================================
class DXGIScreenCap {
private:
    ID3D11Device* d3dDevice = nullptr;
    ID3D11DeviceContext* d3dContext = nullptr;
    IDXGIOutputDuplication* deskDupl = nullptr;
    IDXGIResource* desktopResource = nullptr;
    ID3D11Texture2D* stagingTexture = nullptr;
    DXGI_OUTDUPL_DESC duplDesc;

public:
    DXGIScreenCap() { InitDXGI(); }
    ~DXGIScreenCap() { CleanUp(); }

    void InitDXGI() {
        D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL featureLevel;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                        featureLevels, 1, D3D11_SDK_VERSION,
                                        &d3dDevice, &featureLevel, &d3dContext);
        if (FAILED(hr)) return;

        IDXGIDevice* dxgiDevice = nullptr;
        d3dDevice->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice);

        IDXGIAdapter* dxgiAdapter = nullptr;
        dxgiDevice->GetParent(__uuidof(IDXGIAdapter), (void**)&dxgiAdapter);
        dxgiDevice->Release();

        IDXGIOutput* dxgiOutput = nullptr;
        dxgiAdapter->EnumOutputs(0, &dxgiOutput);
        dxgiAdapter->Release();

        IDXGIOutput1* dxgiOutput1 = nullptr;
        dxgiOutput->QueryInterface(__uuidof(IDXGIOutput1), (void**)&dxgiOutput1);
        dxgiOutput->Release();

        hr = dxgiOutput1->DuplicateOutput(d3dDevice, &deskDupl);
        dxgiOutput1->Release();

        if (FAILED(hr)) return;
        deskDupl->GetDesc(&duplDesc);
    }

    void CleanUp() {
        if (stagingTexture) { stagingTexture->Release(); stagingTexture = nullptr; }
        if (desktopResource) { desktopResource->Release(); desktopResource = nullptr; }
        if (deskDupl) { deskDupl->Release(); deskDupl = nullptr; }
        if (d3dContext) { d3dContext->Release(); d3dContext = nullptr; }
        if (d3dDevice) { d3dDevice->Release(); d3dDevice = nullptr; }
    }

    cv::Mat captureImage() {
        if (!deskDupl) return cv::Mat();

        if (desktopResource) {
            desktopResource->Release();
            desktopResource = nullptr;
        }

        DXGI_OUTDUPL_FRAME_INFO frameInfo;
        HRESULT hr = deskDupl->AcquireNextFrame(50, &frameInfo, &desktopResource);

        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return cv::Mat();
        if (FAILED(hr)) {
            CleanUp();
            InitDXGI();
            return cv::Mat();
        }

        ID3D11Texture2D* gpuTexture = nullptr;
        desktopResource->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&gpuTexture);

        if (!stagingTexture) {
            D3D11_TEXTURE2D_DESC desc;
            gpuTexture->GetDesc(&desc);
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.BindFlags = 0;
            desc.MiscFlags = 0;
            d3dDevice->CreateTexture2D(&desc, nullptr, &stagingTexture);
        }

        d3dContext->CopyResource(stagingTexture, gpuTexture);
        gpuTexture->Release();
        deskDupl->ReleaseFrame();

        D3D11_MAPPED_SUBRESOURCE mappedResource;
        hr = d3dContext->Map(stagingTexture, 0, D3D11_MAP_READ, 0, &mappedResource);
        if (SUCCEEDED(hr)) {
            int width = duplDesc.ModeDesc.Width;
            int height = duplDesc.ModeDesc.Height;

            cv::Mat frame = cv::Mat(height, width, CV_8UC4, mappedResource.pData, mappedResource.RowPitch).clone();
            d3dContext->Unmap(stagingTexture, 0);
            return frame;
        }

        return cv::Mat();
    }
};

DXGIScreenCap g_ScreenCap;

std::wstring GetElapsedTime() {
    long long totalMilliseconds = 0;
    if (isRunning) {
        auto currentTime = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - startTime).count();
        totalMilliseconds = diff + elapsedBeforePause.count();
    } else {
        totalMilliseconds = elapsedBeforePause.count();
    }

    int seconds = static_cast<int>(totalMilliseconds / 1000);
    wchar_t buffer[64];
    swprintf(buffer, 64, L"Timer: %02d:%02d", seconds / 60, seconds % 60);
    return std::wstring(buffer);
}

bool isColorMatch(const cv::Vec4b& current, const cv::Vec4b& target) {
    return (std::abs(current[0] - target[0]) <= COLOR_TOLERANCE and // Blue
            std::abs(current[1] - target[1]) <= COLOR_TOLERANCE and // Green
            std::abs(current[2] - target[2]) <= COLOR_TOLERANCE);  // Red
}

// ==========================================
// ОКОННАЯ ПРОЦЕДУРА (WinAPI)
// ==========================================
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_TIMER: {
        if (!isRunning) {
            cv::Mat frame = g_ScreenCap.captureImage();
            int i = 0;
            while (CHECK_X + i <= 310 ) {
                if (!frame.empty() and CHECK_X + i < frame.cols and CHECK_Y < frame.rows) {
                    cv::Vec4b pixel = frame.at<cv::Vec4b>(CHECK_Y, CHECK_X + i);

                    if (isColorMatch(pixel, TARGET_COLOR)) {
                        startTime = std::chrono::steady_clock::now();
                        isRunning = true;
                        break;
                    }
                }
            i++;
            }
        }

        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBitmap = CreateCompatibleBitmap(hdc, screenWidth, screenHeight);
        HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);

        HBRUSH hBrush = CreateSolidBrush(RGB(0, 0, 0));
        RECT rect = { 0, 0, screenWidth, screenHeight };
        FillRect(memDC, &rect, hBrush);
        DeleteObject(hBrush);

        std::wstring timeStr = GetElapsedTime();
        SetTextColor(memDC, RGB(255, 255, 255));
        SetBkMode(memDC, TRANSPARENT);
        TextOutW(memDC, screenWidth - 105, screenHeight - 650, timeStr.c_str(), static_cast<int>(timeStr.size()));

        BitBlt(hdc, 0, 0, screenWidth, screenHeight, memDC, 0, 0, SRCCOPY);

        SelectObject(memDC, oldBitmap);
        DeleteObject(memBitmap);
        DeleteDC(memDC);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_HOTKEY: {
        if (wParam == 4) {
            if (!isRunning) { // Запуск
                startTime = std::chrono::steady_clock::now();
                isRunning = true;
            }
        }else if (wParam == 5) { // Сброс
            isRunning = false;
            elapsedBeforePause = std::chrono::milliseconds(0);
        } else if (wParam == 6) { // Выход
            DestroyWindow(hwnd);
            return 0;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);
        UnregisterHotKey(hwnd, 4);
        UnregisterHotKey(hwnd, 5);
        UnregisterHotKey(hwnd, 6);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    ShowWindow(GetConsoleWindow(), SW_HIDE);
    const wchar_t CLASS_NAME[] = L"TimerDow";
    WNDCLASSEXW wc = { };
    wc.cbSize        = sizeof(WNDCLASSEXW); // Обязательное поле для WNDCLASSEXW
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WindowProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;

    wc.hIcon   = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
    wc.hIconSm = (HICON)LoadImage(hInstance, MAKEINTRESOURCE(IDI_ICON1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);

    if (!RegisterClassExW(&wc)) return 0;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_APPWINDOW,
        CLASS_NAME, L"timerDow", WS_POPUP,
        0, 0, screenWidth, screenHeight,
        NULL, NULL, hInstance, NULL
    );


    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(hwnd, nCmdShow);

    // Проверка кадра и обновление оверлея каждые 30 мс (~33 FPS)
    SetTimer(hwnd, TIMER_ID, 30, NULL);

    // Ctrl + Shift + Б / ,
    RegisterHotKey(hwnd, 4, MOD_CONTROL | MOD_SHIFT, VK_OEM_COMMA);

    // Ctrl + Shift + Ю / .
    RegisterHotKey(hwnd, 5, MOD_CONTROL | MOD_SHIFT, VK_OEM_PERIOD);

    // Ctrl + Shift + . / /
    RegisterHotKey(hwnd, 6, MOD_CONTROL | MOD_SHIFT, VK_OEM_2);

    MSG msg = { };
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return 0;
}