# AthKey

Bộ gõ tiếng Việt dành cho Windows (x64), kế thừa lõi xử lý tiếng Việt từ [OpenKey](https://github.com/tuyenvm/OpenKey) và tái thiết kế theo **mô hình 2 tiến trình**: bộ gõ nền Win32 thuần chạy siêu nhẹ trên khay hệ thống, tách biệt hoàn toàn với giao diện cài đặt hiện đại chỉ khởi chạy khi cần thiết.

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D4?logo=windows&logoColor=white)
![Architecture](https://img.shields.io/badge/Arch-x64-512BD4)
![UI](https://img.shields.io/badge/UI-WebView2%20%2B%20React%2019-61DAFB?logo=react&logoColor=black)
![License](https://img.shields.io/badge/License-GPL--3.0-blue)

![Giao diện chính của AthKey](assets/screenshots/typing-dark.png)

## Mục lục

- [Hình ảnh & Giao diện](#hình-ảnh--giao-diện)
- [Tính năng chính](#tính-năng-chính)
- [Bắt đầu nhanh & Sử dụng](#bắt-đầu-nhanh--sử-dụng)
- [Điểm cải tiến so với OpenKey gốc](#điểm-cải-tiến-so-với-openkey-gốc)
- [Dành cho nhà phát triển](#dành-cho-nhà-phát-triển)
  - [Kiến trúc hệ thống](#kiến-trúc-hệ-thống)
  - [Cấu trúc thư mục](#cấu-trúc-thư-mục)
  - [Hướng dẫn Build & Phát triển](#hướng-dẫn-build--phát-triển)
- [Giấy phép & Nguồn gốc](#giấy-phép--nguồn-gốc)

---

## Hình ảnh & Giao diện

### Huy hiệu nổi `V` / `E` (Floating Badge) & 8 bảng màu chủ đạo

![Minh họa Floating Badge V/E gần con trỏ gõ và 8 màu chủ đạo](assets/screenshots/floating-badge-demo.gif)

### Các trang chức năng & Cá nhân hóa Sáng / Tối

| Cá nhân hóa 8 màu Accent & Ảnh nền tùy chỉnh | Tự chuyển chế độ theo ứng dụng (Giao diện Sáng) |
| :---: | :---: |
| ![Trang Hệ thống với ảnh nền tùy chỉnh](assets/screenshots/personalization-wallpaper.png) | ![Trang Ứng dụng ở chế độ Sáng](assets/screenshots/smart-switch-light.png) |
| **Gõ tắt hỗ trợ nội dung nhiều dòng** | **Chuyển bảng mã & kiểu chữ qua Clipboard** |
| ![Trang Gõ tắt ở chế độ Tối](assets/screenshots/macros-dark.png) | ![Trang Chuyển mã ở chế độ Sáng](assets/screenshots/convert-light.png) |

---

## Tính năng chính

- **Gõ tiếng Việt chuẩn xác, đầy đủ tùy chọn**
  - Hỗ trợ 4 kiểu gõ: **Telex**, **VNI**, **Simple Telex 1**, **Simple Telex 2**.
  - Hỗ trợ các bảng mã phổ biến: **Unicode**, **TCVN3 (ABC)**, **VNI Windows**, **Unicode tổ hợp**, **CP1258**.
  - Đầy đủ tiện ích gõ: bỏ dấu tự do, kiểm tra chính tả và tự khôi phục từ tiếng Anh/từ gõ sai, cho phép phụ âm `z/f/w/j`, gõ nhanh phụ âm đầu–cuối, tự viết hoa đầu câu và phím tạm tắt kiểm tra chính tả.
- **Huy hiệu trạng thái nổi (Floating Badge `V` / `E`)**
  - Hiển thị phản hồi trực quan mỗi khi chuyển chế độ gõ tại 5 vị trí tùy chọn: **Gần con trỏ gõ**, **Gần trỏ chuột**, **Dưới phải**, **Dưới giữa** hoặc **Trên phải**, có chế độ xem trước trực tiếp.
  - Không chiếm tiêu điểm cửa sổ đang làm việc, không xuất hiện trên `Alt + Tab` hay Taskbar, tự động ẩn khi xem video hoặc chơi game toàn màn hình và tôn trọng thiết lập giảm chuyển động của Windows.
- **Tự chuyển chế độ theo ứng dụng (Smart Switch)**
  - Tự động ghi nhớ chế độ Việt/Anh và bảng mã riêng cho từng phần mềm (`.exe`) ngay khi chuyển cửa sổ.
  - Quản lý danh sách ứng dụng trực quan: chọn nhanh từ các cửa sổ đang mở hoặc thêm thủ công tên tiến trình.
- **Gõ tắt & Chuyển mã nhanh**
  - Hỗ trợ nội dung gõ tắt nhiều dòng, tìm kiếm tức thì, tự động khớp chữ hoa/thường.
  - Nhập và xuất bảng gõ tắt định dạng `.txt` (tương thích UniKey) hoặc `.json`, cho phép chọn gộp thêm vào danh sách hiện có hoặc thay thế toàn bộ.
  - Chuyển đổi bảng mã nhanh qua Clipboard bằng phím tắt riêng kèm tùy chọn đổi chữ hoa/thường hoặc loại bỏ dấu.
- **Giao diện Fluent Design & Cá nhân hóa**
  - Bố cục 5 mục rõ ràng (**Bộ gõ**, **Ứng dụng**, **Gõ tắt**, **Chuyển mã**, **Hệ thống**), hỗ trợ giao diện Sáng / Tối / Theo hệ thống và 8 tông màu chủ đạo.
  - Tùy chỉnh ảnh nền cửa sổ cài đặt (`.png`, `.jpg`, `.jpeg`, `.webp`, `.bmp`): kéo thả chọn tâm hiển thị, điều chỉnh độ mờ, lớp phủ và độ trong suốt của thẻ nội dung.
  - Tùy chỉnh âm báo riêng biệt khi bật tiếng Việt (`V`) và chuyển sang tiếng Anh (`E`) bằng tệp `.mp3`, `.wav` hoặc `.ogg` (giải mã sẵn trong RAM, phát qua WASAPI độ trễ thấp), kèm thanh điều chỉnh âm lượng độc lập.

## Bắt đầu nhanh & Sử dụng

- **Yêu cầu hệ thống:** Windows 10 hoặc Windows 11 (64-bit) có cài sẵn Microsoft Edge WebView2 Runtime (mặc định đã có trên Windows 11 và hầu hết máy Windows 10 cập nhật).
- **Khởi chạy:** Giải nén gói phát hành và mở `AthKey.exe`.
  - **Nhấp chuột trái** vào biểu tượng dưới khay hệ thống (System Tray) để chuyển nhanh `V` / `E`.
  - **Nhấp đúp chuột trái** vào biểu tượng để mở nhanh **Bảng điều khiển**.
  - **Nhấp chuột phải** vào biểu tượng để mở **Bảng điều khiển** hoặc thoát bộ gõ.
- **Phím tắt chuyển ngôn ngữ:** Mặc định là `Ctrl + Shift` (có thể đổi sang `Alt + Z` hoặc tổ hợp phím bất kỳ trong Bảng điều khiển).
- **Gõ trong game / ứng dụng chạy quyền Admin:** Nếu cần gõ tiếng Việt trong các phần mềm khởi chạy với quyền Quản trị viên, hãy bật tùy chọn **Chạy với quyền Administrator** tại trang **Hệ thống**.
- **Lưu trữ dữ liệu & Chế độ Portable:**
  - Mặc định mọi thiết lập, bảng gõ tắt và tệp cá nhân hóa được lưu gọn trong `%APPDATA%\AthKey\`, không ghi rác vào Registry.
  - **Portable Mode:** Tạo hoặc đặt sẵn tệp `config.json` nằm cùng thư mục với `AthKey.exe` để ứng dụng lưu toàn bộ dữ liệu ngay tại thư mục đó.
  - **Chuyển tiếp từ OpenKey:** Trong lần chạy đầu tiên, nếu máy có sẵn dữ liệu OpenKey cũ, AthKey sẽ tự động chuyển toàn bộ cài đặt, danh sách Smart Switch và bảng gõ tắt sang định dạng mới.

## Điểm cải tiến so với OpenKey gốc

- **Nhẹ bộ nhớ nhờ tách rời giao diện:** Tiến trình gõ nền không nhúng giao diện nặng; chỉ khi bạn mở Bảng điều khiển thì cửa sổ cài đặt mới khởi chạy, và toàn bộ bộ nhớ giao diện được giải phóng ngay khi đóng cửa sổ.
- **Giữ kết nối bàn phím ổn định hơn:** Khắc phục tình trạng đơ hoặc tự mất bộ gõ khi ứng dụng đích bị treo tạm thời; loại bỏ lỗi xóa nhầm ký tự ở cửa sổ khác khi chuyển tác vụ nhanh.
- **Bảo toàn dữ liệu Clipboard:** Giữ nguyên định dạng văn bản giàu (HTML, RTF) khi bộ gõ dùng phương thức dán Clipboard, đồng thời tự động chuyển sang gửi từng phím nếu phát hiện trong Clipboard đang chứa ảnh hoặc tệp sao chép.
- **Tương thích trình duyệt linh hoạt:** Cho phép thêm/bớt danh sách trình duyệt nhân Chromium ngay trên giao diện thay vì cố định cứng trong phần mềm.
- **Hoàn thiện các chi tiết gõ thực tế:** Sửa lỗi nhớ sai trạng thái Việt/Anh đối với ứng dụng dùng bảng mã khác Unicode, sửa lỗi dư khoảng trắng khi dùng gõ tắt ở chế độ tiếng Anh, đồng thời mở khóa đầy đủ tính năng bỏ dấu tự do và kiểu gõ Simple Telex 2.

---

## Dành cho nhà phát triển

### Kiến trúc hệ thống

| Thành phần | Vai trò kỹ thuật |
| --- | --- |
| `AthKey.exe` | Tiến trình nền Win32 thuần: quản lý hook bàn phím (`WH_KEYBOARD_LL`), Raw Input chuột và sự kiện chuyển cửa sổ (`EVENT_SYSTEM_FOREGROUND`), lõi xử lý tiếng Việt, `FloatingBadge` vẽ bằng GDI+ premultiplied ARGB, `ConfigStore`, `MediaStore`, `IpcServer` và `ProcessLauncher`. |
| `AthKeyUI.exe` | Ứng dụng host WebView2 hiển thị giao diện cấu hình viết bằng React 19, TypeScript và Vite. Đóng vai trò stateless client: chỉ đọc trạng thái và gửi yêu cầu cập nhật về tiến trình nền. |
| Named Pipe IPC | Giao tiếp hai chiều theo chuẩn JSON-Lines trên Named Pipe gắn với SID của người dùng hiện tại, bảo vệ bằng DACL riêng và chạy trên worker thread tách biệt khỏi luồng xử lý phím (Hook Thread). |

Các nguyên tắc thiết kế cốt lõi:
- **Không chặn luồng gõ phím (Zero I/O trên Hook Thread):** Mọi thao tác đọc/ghi đĩa, đồng bộ IPC và giải mã/phát âm thanh tùy chỉnh (`.mp3`, `.wav`, `.ogg` qua WASAPI / `miniaudio`) đều được đẩy sang luồng nền hoặc debounce theo chu kỳ.
- **Một đầu ghi duy nhất & Atomic Write:** Chỉ `AthKey.exe` chịu trách nhiệm lưu `config.json` và `macros.json` thông qua tệp tạm `.tmp` kết hợp `FlushFileBuffers` và `MoveFileExW`, ngăn lỗi hỏng cấu hình khi mất điện hoặc tắt máy đột ngột.
- **Hạ quyền an toàn cho giao diện:** Khi `AthKey.exe` chạy ở quyền Administrator, `ProcessLauncher` tự động khởi tạo `AthKeyUI.exe` ở mức **Medium Integrity** để giữ nguyên cơ chế sandbox của WebView2 và tránh lỗi phân quyền khi mở hộp thoại chọn tệp.
- **Kiểm chứng tệp tài nguyên:** `MediaStore` kiểm tra chữ ký định dạng thực tế (magic bytes) của tệp ảnh nền và tệp âm thanh trước khi nạp, ngăn chặn các tệp sai định dạng hoặc giả phần mở rộng.

### Cấu trúc thư mục

```text
AthKey/
├── Sources/AthKey/
│   ├── engine/                     Lõi xử lý tiếng Việt, chính tả, gõ tắt, Smart Switch, chuyển mã
│   └── win32/
│       ├── AthKey/                 Solution AthKey.sln và mã nguồn tiến trình nền AthKey.exe
│       ├── AthKeyCore/             ConfigStore, MediaStore, IpcServer, FloatingBadge, ProcessLauncher
│       ├── AthKeyUI/               Host WebView2 (AthKeyUI.exe) và IpcClient
│       ├── shared/                 Schema cấu hình, giao thức IPC, bộ dựng icon dùng chung
│       ├── ui-web/                 Mã nguồn giao diện React 19 + TypeScript + Vite
│       └── third_party/            Thư viện SDK WebView2 và miniaudio (WASAPI + giải mã MP3/WAV/OGG)
├── assets/screenshots/             Hình ảnh và ảnh động minh họa giao diện
├── scripts/build-release.ps1       Script tự động hóa quy trình build và đóng gói
└── LICENSE
```

### Hướng dẫn Build & Phát triển

#### Yêu cầu công cụ

- Windows 10/11 (x64)
- Visual Studio 2022 hoặc Visual Studio Build Tools với workload **Desktop development with C++** (`v143` toolset)
- Node.js (kèm `npm`)

#### Build gói phát hành hoàn chỉnh

Chạy script tại thư mục gốc của dự án:

```powershell
.\scripts\build-release.ps1
```

Các tham số hỗ trợ:
- `-StopRunning`: Tự động đóng tiến trình `AthKey` và `AthKeyUI` đang chạy trước khi biên dịch.
- `-Zip`: Nén thêm gói phát hành thành tệp `dist/AthKey-Windows-x64.zip`.

Script tự động build giao diện web, biên dịch hai tiến trình C++ ở cấu hình `Release|x64`, gom tệp qua thư mục tạm và kiểm tra khóa tệp trước khi xuất ra `dist/AthKey-Windows-x64/`:

```text
dist/AthKey-Windows-x64/
├── AthKey.exe
└── app/
    ├── AthKeyUI.exe
    └── ui-dist/
```

#### Chế độ phát triển giao diện (UI Dev Mode)

```powershell
cd Sources/AthKey/win32/ui-web
npm install
npm run dev
```

- **Chạy thử trên trình duyệt:** Mở địa chỉ dev server trên trình duyệt thông thường để phát triển giao diện độc lập với dữ liệu mô phỏng (Mock Mode).
- **Kết nối thật với bộ gõ nền:** Chạy `AthKey.exe`, sau đó khởi chạy `AthKeyUI.exe --dev` để nạp trực tiếp giao diện từ Vite dev server kèm hỗ trợ Hot Module Replacement.

---

## Giấy phép & Nguồn gốc

Dự án được phát triển dựa trên mã nguồn mở [OpenKey](https://github.com/tuyenvm/OpenKey) của tác giả **Mai Vũ Tuyên** và phân phối theo giấy phép **GNU General Public License v3.0** (chi tiết xem tại [LICENSE](LICENSE)).
