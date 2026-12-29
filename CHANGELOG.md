# Changelog

Tất cả các thay đổi đáng chú ý của **AthKey** được ghi nhận tại tệp này.
Định dạng theo chuẩn [Keep a Changelog](https://keepachangelog.com/vi/1.1.0/) và đánh số phiên bản theo [Semantic Versioning](https://semver.org/).

## [1.0.2] - 2026-12-29

### Cải tiến
- **Thay thế global mouse hook `WH_MOUSE_LL` bằng Raw Input:** Chuyển cơ chế bắt sự kiện nhấn/nhả chuột trong `OpenKey.cpp` sang cửa sổ ẩn (`HWND_MESSAGE`) đăng ký Raw Input (`RIDEV_INPUTSINK`), loại bỏ overhead gọi hook trên mọi chuyển động chuột trong hệ thống.
- **Ghi cấu hình bất đồng bộ trên luồng nền (`ConfigStore`):** Đưa toàn bộ thao tác lưu `config.json` sang luồng ghi nền dùng hàng đợi snapshot theo generation (giữ ghi nguyên tử `atomicWriteFile`) và xả đồng bộ (`flush` / `shutdown`) khi thoát ứng dụng hoặc nhận `WM_QUERYENDSESSION` / `WM_ENDSESSION`, loại bỏ tình trạng chặn luồng chính.
- **Khởi chạy `AthKeyUI.exe` và phát âm báo không chặn luồng chính:** Chuyển `ProcessLauncher::openUI` sang luồng nền (bỏ `LOGON_WITH_PROFILE` khi hạ quyền Medium Integrity, cấp `AllowSetForegroundWindow` và chống mở trùng bằng cờ nguyên tử), đồng thời chuyển cả fallback `MessageBeep` và kiểm tra tệp `.mp3` trong `MediaStore` sang luồng audio worker.
- **Thiết kế lại đồng bộ logo ứng dụng và huy hiệu `V` / `E`:** Cập nhật `icon.ico`, `StatusViet.ico`, `StatusEng.ico`, hợp nhất logic vẽ bằng `paintSquircleBadge` trong `BadgeIconRenderer.h` cho khay hệ thống, `FloatingBadge` và sidebar Web UI với nền gradient phẳng 135°, đường dẫn glyph vector đồng nhất và bảng màu `slate` (Trung tính) nền sáng chữ tối.
- **Tối ưu hiệu năng hiển thị và tương tác cho giao diện `ui-web`:**
  - Tách biệt state vào `ToastBanner`, `MacroForm`, `ManualAddAppForm` và bọc `Sidebar` bằng `React.memo` với props nguyên thủy để tránh re-render toàn ứng dụng; gộp thao tác kéo vị trí ảnh nền trong `BackgroundSettingsPanel` theo `requestAnimationFrame` kèm cache `DOMRect`.
  - Áp dụng `contain: layout style`, `content-visibility: auto` cho danh sách mục dữ liệu, tự tắt `backdrop-filter` khi độ mờ thẻ đạt `100%` (`data-card-opaque`), rút gọn CSS `filter` ảnh nền và chuyển bóng đổ sidebar overlay sang `::after` với `opacity`.
  - Bỏ qua cập nhật/thông báo trùng cho `initial_state`, cache trạng thái theme/accent trong `theme.ts`, cache phiên bản ứng dụng trong `OpenKeyHelper`, loại bỏ `reloadLanguageIcons` thừa lúc khởi động `AthKeyUI` và nâng build target Vite lên `es2022`.

### Sửa lỗi
- **Phân biệt nhấp đơn và nhấp đúp trên biểu tượng khay hệ thống:** Dùng bộ hẹn giờ tối đa `220 ms` (theo `GetDoubleClickTime`) trong `SystemTrayHelper` để nhấp đúp mở cài đặt không còn vô tình chuyển đổi trạng thái `V` / `E`, đồng thời hủy thao tác nhấp đơn đang chờ khi mở menu chuột phải.
- **Độ tin cậy của cầu nối IPC và các hộp thoại trong `ui-web`:** Kiểm tra cấu trúc và lọc danh sách sự kiện hợp lệ (`parseHostMessage`, `VALID_IPC_EVENTS`) trong `ipc.ts`; chống race condition khi tải danh sách tiến trình trong `ProcessPickerModal`; giữ lại giá trị âm lượng âm báo chưa kịp lưu khi chuyển trang trong `GeneralPage`; chỉ đăng ký lắng nghe sự kiện khi dialog, tooltip hoặc chế độ ghi phím tắt đang mở.

### Thay đổi
- **Đổi tên miền ảo WebView2 sang `.example`:** Chuyển virtual host từ `athkey.local` và `athkey-media.local` sang `athkey.example` và `athkey-media.example` trong `WebViewHost.cpp` và `ipc.ts` nhằm tránh trễ phân giải mDNS `.local` trên Windows.
- **Tái cấu trúc mã nguồn frontend & dọn dẹp kho lưu trữ:** Loại bỏ mã thừa trong `ui-web`, tách hằng số dùng chung sang `lib/badge.ts`, sử dụng trực tiếp thuộc tính HTML chuẩn `popover="manual"` / `closedby="any"`, và đưa `TEST_PLAN.md` vào `.gitignore` (gỡ theo dõi khỏi Git).

## [1.0.1] - 2026-12-26

### Cải tiến
- **Zero I/O trên luồng hook khi chuyển ngôn ngữ & bảng mã:** Chuyển `onInputMethodChangedFromHotKey`, `onInputMethodChangedFromSmartSwitch` và thao tác đổi bảng mã từ Smart Switch sang cơ chế lưu trì hoãn (`scheduleDeferredSave`), giảm độ trễ và tránh ghi đĩa liên tục.
- **Cache song song icon khay hệ thống `V` / `E` và theme hệ thống:** Lưu sẵn đồng thời hai `HICON` cho chế độ Tiếng Việt và Tiếng Anh cùng trạng thái Sáng/Tối của Windows (chỉ đọc lại Registry khi nhận `WM_SETTINGCHANGE`), loại bỏ vẽ lại icon và truy vấn Registry lặp lại mỗi lần chuyển ngôn ngữ.
- **Chuyển ngôn ngữ thống nhất qua lệnh IPC `toggle_language`:** Nút logo `V`/`E` trên thanh bên kích hoạt đầy đủ luồng chuyển ngôn ngữ của Core (reset phiên gõ, học Smart Switch, phát âm báo, hiện Floating Badge) kết hợp cập nhật lạc quan (optimistic UI) và chống lệch trạng thái khi bấm liên tục.
- **Logo sidebar `V` / `E` sắc nét bằng inline SVG:** Chuyển glyph `V` / `E` sang vector path theo chuẩn Segoe UI Bold khớp với icon titlebar/tray, căn giữa chính xác ở mọi mức DPI (kèm bù quang học cho chữ `V`), hiệu ứng chuyển nền mượt hơn qua lớp `::before` và tương thích chế độ `forced-colors`.
- **Tối ưu hiệu năng `FloatingBadge`:** Chỉ xóa cache khi `theme` hoặc `accentColor` thay đổi; tránh neo vị trí `near-caret` vào chính cửa sổ cài đặt `AthKeyUI`.

### Sửa lỗi
- **Đặt lại phiên gõ đồng bộ (`resetTypingSession`):** Xóa bộ đệm độ dài ký tự `_syncKey` song song với `startNewSession()` mỗi khi đổi ngôn ngữ hoặc bảng mã từ phím tắt, khay hệ thống, Smart Switch hoặc giao diện, tránh lỗi xóa lệch ký tự trên bảng mã đa byte.
- **Lọc tiến trình mục tiêu của Smart Switch (`isValidSmartSwitchTarget`):** Tự động loại trừ và dọn sạch các tiến trình hệ thống/nội bộ (`explorer.exe`, `AthKey.exe`, `AthKeyUI.exe`, `UnknownProgram`, v.v.) khỏi `config.json`.
- **Phím tắt chuyển mã nhanh mặc định:** Khởi tạo đúng mặc định `Ctrl + Shift + F9` trong `ConfigSchema.h`.
- **Định vị tooltip thanh bên:** Kiểm tra đầy đủ `anchor-name` cho CSS Anchor Positioning và đồng bộ class `.is-tooltip-anchor` theo state React trong `useLayoutEffect`, khắc phục lỗi lệch hoặc mất neo tooltip khi re-render.

### Thay đổi
- **Đơn giản hóa định dạng âm báo tùy chỉnh sang `.mp3`:** Gỡ bỏ luồng xử lý `.wav` thủ công trong `MediaStore` và đồng bộ hộp thoại chọn tệp, thông báo UI cùng `README.md` sang định dạng `.mp3` (tối đa `5 MB`) phát qua MCI trên luồng nền.

### Tài liệu
- Bổ sung `CHANGELOG.md`, `FEATURES.md` và `TEST_PLAN.md`.

## [1.0.0] - 2026-12-25

### Phát hành ban đầu
- Kiến trúc 2 tiến trình cho Windows x64: tiến trình nền Win32 thuần (`AthKey.exe`) tách biệt khỏi giao diện cài đặt WebView2 + React 19 (`AthKeyUI.exe`), giao tiếp qua Named Pipe IPC bảo vệ bằng DACL theo User SID.
- Đầy đủ 4 kiểu gõ (**Telex**, **VNI**, **Simple Telex 1**, **Simple Telex 2**) và 5 bảng mã (**Unicode**, **TCVN3**, **VNI Windows**, **Unicode tổ hợp**, **CP1258**).
- Huy hiệu nổi `V` / `E` (`FloatingBadge`) bằng GDI+ premultiplied ARGB hỗ trợ 5 vị trí, đa màn hình/DPI và tự ẩn khi toàn màn hình.
- Tự chuyển chế độ theo ứng dụng (**Smart Switch**), **Gõ tắt** nhiều dòng (nhập/xuất `.json` và `.txt` UniKey), **Chuyển mã Clipboard**, 8 tông màu chủ đạo, tùy chỉnh ảnh nền và âm báo chuyển chế độ.
- Tự động di chuyển dữ liệu từ OpenKey cũ, hỗ trợ chế độ Portable và nâng/hạ quyền Administrator trực tiếp trên giao diện.
