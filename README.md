# AthKey

Bộ gõ tiếng Việt cá nhân cho Windows (x64), phát triển từ lõi xử lý tiếng Việt của [OpenKey](https://github.com/tuyenvm/OpenKey) theo **kiến trúc 2 tiến trình** (`AthKey.exe` chạy nền nhẹ + `AthKeyUI.exe` giao diện WebView2/React chỉ mở khi chỉnh cấu hình).

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D4?logo=windows&logoColor=white)
![Architecture](https://img.shields.io/badge/Arch-x64-512BD4)
![UI](https://img.shields.io/badge/UI-WebView2%20%2B%20React%2019-61DAFB?logo=react&logoColor=black)
![License](https://img.shields.io/badge/License-GPL--3.0-blue)

## Mục lục

- [Tính năng nổi bật](#tính-năng-nổi-bật)
- [Kiến trúc 2 tiến trình](#kiến-trúc-2-tiến-trình)
- [Sử dụng & Lưu trữ](#sử-dụng--lưu-trữ)
- [Cải tiến & Lỗi đã sửa so với OpenKey gốc](#cải-tiến--lỗi-đã-sửa-so-với-openkey-gốc)
- [Cấu trúc thư mục](#cấu-trúc-thư-mục)
- [Yêu cầu & Hướng dẫn build](#yêu-cầu--hướng-dẫn-build)
- [Giấy phép & Nguồn gốc](#giấy-phép--nguồn-gốc)

## Tính năng nổi bật

- **Lõi gõ tiếng Việt đầy đủ**
  - Kiểu gõ: Telex, VNI, **Simple Telex 1**, **Simple Telex 2**.
  - Bảng mã: Unicode, TCVN3 (ABC), VNI Windows, Unicode tổ hợp, CP1258.
  - Bỏ dấu tự do (`freeMark`), kiểm tra và tự khôi phục từ sai chính tả, cho phép phụ âm `z/f/w/j`, gõ nhanh Telex/phụ âm đầu–cuối, viết hoa chữ cái đầu câu, tạm tắt chính tả/bộ gõ nhanh.
- **Floating Badge Win32 thuần (`V` / `E`)**
  - Hình học Squircle (`42 DIP`), pre-render bitmap 32-bit premultiplied ARGB bằng GDI+ với bóng mờ đa lớp, đồng bộ bảng màu theo Accent Color (`BadgeIconRenderer.h`) và đạt độ tương phản viền chuẩn WCAG 1.4.11 (`≥ 3:1`).
  - Hỗ trợ 5 vị trí: **Gần con trỏ gõ (`near-caret`)**, **Gần chuột**, **Dưới phải**, **Dưới giữa**, **Trên phải**; tùy chỉnh thời gian hiển thị (`160–1500 ms`) và xem trước trực tiếp (Live Preview).
  - Đồ thị chuyển động 3 pha tôn trọng cài đặt **Reduced Motion** của Windows (`SPI_GETCLIENTAREAANIMATION`), không cướp focus, không xuất hiện trên Alt+Tab hay Taskbar.
  - Kiểm soát hiển thị khi tự chuyển ngôn ngữ theo ứng dụng (`shouldShowOnSmartSwitch`) và tự ẩn khi chạy toàn màn hình (D3D Exclusive, Presentation Mode, Borderless Windowed).
- **Ứng dụng thông minh (Smart Switch)**
  - Ghi nhớ chế độ Anh/Việt và bảng mã theo từng tệp thực thi `.exe`.
  - Tự học khi chuyển cửa sổ (debounce ghi đĩa `500 ms`), hỗ trợ chọn nhanh từ danh sách cửa sổ đang mở hoặc nhập tay tên tiến trình.
- **Gõ tắt (Macros) & Chuyển mã nhanh**
  - Tìm kiếm theo thời gian thực, hỗ trợ nội dung nhiều dòng, nhập/xuất `.txt` (tương thích UniKey) và `.json` (`AthKeyMacros.json`) với tùy chọn gộp thêm hoặc thay thế toàn bộ.
  - Chuyển mã nhanh nội dung Clipboard với tùy chọn đổi kiểu chữ, bỏ dấu và phím tắt riêng.
- **Giao diện Windows 11 Fluent Design & Cá nhân hóa**
  - 5 trang trực quan: **Bộ gõ**, **Ứng dụng**, **Gõ tắt**, **Chuyển mã**, **Hệ thống**.
  - Dark / Light / System mode, 8 bảng màu chủ đạo (Accent Color), đồng bộ màu thanh tiêu đề DWM và icon Titlebar `V`/`E` theo thời gian thực, hỗ trợ `PerMonitorV2` DPI.
  - **Ảnh nền tùy chỉnh** (`.png`, `.jpg`, `.jpeg`, `.webp`, `.bmp`, tối đa `15 MB`): kéo thả chỉnh tâm lấy nét (X/Y), nhấp đúp căn giữa, 4 kiểu hiển thị (`Lấp đầy`, `Vừa khung`, `Kéo giãn`, `Lặp ô`), tùy chỉnh độ phủ nền, làm mờ, độ trong suốt thẻ và độ sáng ảnh.
  - **Âm báo chuyển ngôn ngữ riêng cho `V` và `E`**: chọn tệp `.wav` hoặc `.mp3` (tối đa `5 MB`) độc lập cho bật (`V`) và tắt (`E`) tiếng Việt, thanh trượt âm lượng `0%–100%` hoặc dùng âm mặc định hệ thống (`MessageBeep`).

## Kiến trúc 2 tiến trình

| Thành phần | Vai trò chính |
| --- | --- |
| `AthKey.exe` | Tiến trình nền tại System Tray: giữ hook bàn phím/chuột/cửa sổ, lõi xử lý tiếng Việt, `FloatingBadge` Win32 thuần, `ConfigStore`, `MediaStore`, `IpcServer` và `ProcessLauncher`. |
| `AthKeyUI.exe` | Cửa sổ cài đặt nhúng WebView2 (React 19 + TypeScript + Vite). Chỉ chạy khi mở Bảng điều khiển; đóng cửa sổ là giải phóng toàn bộ tiến trình `msedgewebview2.exe`. |
| Named Pipe IPC | Giao tiếp 2 chiều JSON-Lines qua `\\.\pipe\OpenKeyIPC_<UserSID>` với DACL chỉ cấp quyền cho đúng User SID hiện tại, tách worker thread khỏi Hook Thread. |

Khi `AthKey.exe` chạy ở quyền Administrator, `ProcessLauncher` tự động hạ token của `AthKeyUI.exe` về **Medium Integrity** (qua `explorer.exe`) để bảo toàn sandbox WebView2 và tránh lỗi UIPI khi mở hộp thoại chọn tệp.

## Sử dụng & Lưu trữ

- **Chạy mặc định:** Giải nén gói phát hành và chạy `AthKey.exe`. Nhấp biểu tượng trên khay hệ thống hoặc nhấn phím tắt để chuyển `V` / `E`, nhấp chuột phải để mở Bảng điều khiển.
- **Vị trí dữ liệu:** Lưu gọn tại `%APPDATA%\AthKey\` (`config.json`, `macros.json` và thư mục `media/`).
- **Portable Mode:** Đặt sẵn tệp `config.json` ngay cạnh `AthKey.exe` để lưu toàn bộ cấu hình và dữ liệu tại chỗ.
- **Tự động di chuyển từ OpenKey:** Khi chưa có dữ liệu AthKey, ứng dụng tự động đọc một lần cấu hình, Smart Switch và bảng gõ tắt từ Registry OpenKey cũ (`HKCU\SOFTWARE\TuyenMai\OpenKey`) hoặc thư mục `%APPDATA%\OpenKey\`.

## Cải tiến & Lỗi đã sửa so với OpenKey gốc

### Độ ổn định Hook & Lõi xử lý

- **Chống treo/mất hook `WH_KEYBOARD_LL` khi IME không phản hồi:** bổ sung kiểm tra `hIME != nullptr` và thay `SendMessage` bằng `SendMessageTimeoutW(..., SMTO_ABORTIFHUNG, 20ms)`.
- **Khắc phục lỗi crash tiềm ẩn trong `getFrontMostAppExecuteName()`:** kiểm tra cửa sổ/PID/handle hợp lệ, dùng `PROCESS_QUERY_LIMITED_INFORMATION` kết hợp `QueryFullProcessImageNameW`.
- **Gỡ bỏ `SendMessage(HWND_BROADCAST, WM_CHAR, VK_BACK, 0L)`:** tránh xóa nhầm ký tự ở ứng dụng nền hoặc gây khựng khi chuyển cửa sổ.
- **Sửa mặt nạ bit `vLanguage` trong Smart Switch** (`& 0x01`) để không sai lệch với ứng dụng có `codeTable > 0`.
- **Sửa nhánh gõ tắt ở chế độ Tiếng Anh:** trả về `-1` thay vì `NULL`, tránh lọt phím Space hoặc dấu ngắt thừa.
- **Mở khóa tính năng có sẵn trong engine:** kích hoạt `vFreeMark` (bỏ dấu tự do) và `Simple Telex 2` (`vInputType = 3`).

### Bảo toàn Clipboard & Tương thích hệ thống

- **Bảo toàn Clipboard đa định dạng khi gửi phím qua Clipboard:** tự phát hiện ảnh/tệp (`CF_BITMAP`, `CF_DIB`, `CF_DIBV5`, `CF_HDROP`, `CF_ENHMETAFILE`) để chuyển sang gửi từng phím; sao lưu và khôi phục `CF_UNICODETEXT`, `CF_HTML`, `CF_RTF` (tối đa `8 MB`); kiểm tra `GetClipboardSequenceNumber()` trước khi khôi phục.
- **Sửa rò rỉ khóa Clipboard:** đảm bảo gọi `CloseClipboard()` ở mọi nhánh thoát sớm trong `getClipboardText()`.
- **Danh sách trình duyệt Chromium tùy biến động:** cấu hình `chromiumApps` trực tiếp trên giao diện thay vì cố định trong mã nguồn.
- **Chuẩn hóa tương thích Windows 10/11:** manifest `PerMonitorV2`, thay `GetTempPath2` bằng `GetTempPathW`, gỡ `getContentOfUrl` và `Urlmon.lib` thừa.

### Hiệu năng, Lưu trữ & Quản lý tài nguyên

- **Atomic Write (Single Writer):** chỉ `AthKey.exe` ghi `config.json` / `macros.json` qua `.tmp` → `FlushFileBuffers` → `MoveFileExW`; toàn bộ disk I/O và IPC tách khỏi Hook Thread.
- **Quản lý khởi động cùng Windows sạch sẽ:** chỉ đồng bộ khi trạng thái thay đổi, dùng `CreateProcessW` (`CREATE_NO_WINDOW`) thay `WinExec`, chuẩn hóa entry Registry Run & Task Scheduler sang `AthKey` và tự dọn entry `OpenKey` cũ.
- **`MediaStore` riêng biệt:** kiểm tra **magic bytes** cho tệp âm thanh và ảnh nền để chặn tệp giả đuôi; phát `.mp3` qua một worker thread duy nhất và giải phóng MCI an toàn trong `OpenKeyFree()`.
- **Tối ưu khay hệ thống, `FloatingBadge` & WebView2:** cache 4 `HICON` tray, sửa định dạng hiển thị phím chức năng (`F9`, `Ctrl + Shift + F9`), cache theme hệ thống và cờ animation trong `FloatingBadge`, debounce `140 ms` kèm deep-merge cấu hình badge, gỡ `backdrop-filter` khỏi `.data-row` để cuộn danh sách mượt hơn.

## Cấu trúc thư mục

```text
AthKey/
├── Sources/AthKey/
│   ├── engine/
│   └── win32/
│       ├── AthKey/
│       ├── AthKeyCore/
│       ├── AthKeyUI/
│       ├── shared/
│       ├── ui-web/
│       └── third_party/webview2/
├── scripts/build-release.ps1
└── LICENSE
```

- `engine/` — Lõi xử lý gõ tiếng Việt, chính tả, gõ tắt, Smart Switch và chuyển mã.
- `win32/AthKey/` — Tiến trình nền `AthKey.exe` và solution `AthKey.sln`.
- `win32/AthKeyCore/` — `ConfigStore`, `MediaStore`, `IpcServer`, `FloatingBadge`, `ProcessLauncher`.
- `win32/AthKeyUI/` — Host WebView2 `AthKeyUI.exe` và `IpcClient`.
- `win32/shared/` — `ConfigSchema.h`, `IpcProtocol.h`, `BadgeIconRenderer.h`, `json.hpp`.
- `win32/ui-web/` — Giao diện cấu hình React + TypeScript + Vite.
- `scripts/build-release.ps1` — Script build trọn gói có thư mục staging và kiểm tra khóa tệp.

## Yêu cầu & Hướng dẫn build

### Yêu cầu môi trường

- **Để chạy:** Windows 10/11 (x64) và Microsoft Edge WebView2 Runtime (có sẵn trên Windows 11 và đa số hệ thống Windows 10).
- **Để build:** Windows 10/11 (x64), Visual Studio 2022 hoặc Build Tools có workload C++ (`v143` toolset), Node.js & npm.

### Build trọn gói

```powershell
.\scripts\build-release.ps1
```

Các tùy chọn:
- `-StopRunning` — Tự dừng tiến trình `AthKey` / `AthKeyUI` đang chạy trước khi build.
- `-Zip` — Đóng gói thêm tệp `dist/AthKey-Windows-x64.zip`.

Script tạo bản build trong thư mục staging tạm và kiểm tra khóa tệp trên `AthKey.exe` / `app/AthKeyUI.exe` trước khi thay thế thư mục đích.

Cấu trúc gói đầu ra tại `dist/AthKey-Windows-x64/`:
- `AthKey.exe`
- `app/AthKeyUI.exe`
- `app/ui-dist/`

### Chế độ phát triển giao diện (Dev Mode)

```powershell
cd Sources/AthKey/win32/ui-web
npm run dev
```

Mở trực tiếp địa chỉ dev server trên trình duyệt để chạy với dữ liệu giả (Mock Mode), hoặc khởi chạy `AthKeyUI.exe --dev` để hot-reload giao diện kết nối thật tới `AthKey.exe`.

## Giấy phép & Nguồn gốc

Phát triển dựa trên mã nguồn mở [OpenKey](https://github.com/tuyenvm/OpenKey) của tác giả Mai Vũ Tuyên, phát hành theo giấy phép GNU GPL v3.0 (xem [LICENSE](LICENSE)).
