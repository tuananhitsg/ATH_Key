# Changelog

Tất cả các thay đổi đáng chú ý của **AthKey** được ghi nhận tại tệp này.
Định dạng theo chuẩn [Keep a Changelog](https://keepachangelog.com/vi/1.1.0/) và đánh số phiên bản theo [Semantic Versioning](https://semver.org/).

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
