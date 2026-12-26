# Bộ Kiểm Thử Chức Năng & Hiệu Năng AthKey (Theo Stage & Sub-stage)

Tài liệu này tổ chức toàn bộ quy trình kiểm thử **AthKey** (Windows x64) thành **8 Stage** và **21 Sub-stage** theo thứ tự thực thi thực tế, tập trung vào **hiệu năng, mức tiêu thụ tài nguyên, kiến trúc 2 tiến trình, các tính năng mới và các bản vá lỗi nâng cấp** so với OpenKey gốc.

---

## 1. Phạm Vi & Nguyên Tắc Loại Trừ

### Các chức năng KHÔNG kiểm thử lại (kế thừa nguyên bản từ OpenKey gốc)

- Thuật toán gõ tiếng Việt cơ bản: kiểu gõ `Telex`, `VNI`, `Simple Telex 1`.
- Bảng mã cơ bản: `Unicode dựng sẵn`, `TCVN3 (ABC)`, `VNI Windows`, `Unicode tổ hợp`, `CP 1258`.
- Quy tắc chính tả & gõ nhanh có sẵn: đặt dấu kiểu mới/cũ, kiểm tra chính tả, khôi phục từ sai, phụ âm `z/w/j/f`, tạm tắt chính tả (`Ctrl`), tạm tắt bộ gõ (`Alt`), gõ nhanh Telex (`cc/gg/kk...`), gõ tắt phụ âm đầu/cuối, viết hoa đầu câu.
- Bung gõ tắt một dòng ở chế độ Tiếng Việt, tự viết hoa gõ tắt (`Auto Caps`), nhập/xuất tệp `.txt` chuẩn UniKey.
- Thuật toán chuyển mã văn bản thuần cơ bản, đổi chữ HOA/thường và bỏ dấu tiếng Việt.

### Công cụ đo đạc dùng chung cho các Stage

Sử dụng **Task Manager** (bật thêm cột `Threads`, `GDI objects`), **Process Explorer** (cột `Integrity`), **Process Monitor (ProcMon)**, hoặc chạy lệnh PowerShell sau để đo nhanh RAM & số luồng:

```powershell
Get-Process AthKey, AthKeyUI, msedgewebview2 -ErrorAction SilentlyContinue |
  Select-Object ProcessName, Id,
    @{Name="WorkingSet_MB";Expression={[math]::Round($_.WorkingSet64 / 1MB, 2)}},
    @{Name="Private_MB";Expression={[math]::Round($_.PrivateMemorySize64 / 1MB, 2)}},
    @{Name="Threads";Expression={$_.Threads.Count}}
```

---

## 2. Tổng Quan Lộ Trình Các Stage Kiểm Thử

| Stage | Tên giai đoạn kiểm thử | Số Sub-stage | Mã Test Case | Tiêu chí hoàn thành (DoD) |
| --- | --- | :---: | --- | --- |
| **Stage 0** | Đóng gói Release & Đo Baseline nền | 2 (`0.1`–`0.2`) | `BUILD-01`..`02`, `BASE-01` | Script build không làm hỏng bản đang chạy; ghi nhận được mốc RAM/GDI/Threads nền của `AthKey.exe` |
| **Stage 1** | Hiệu năng, Tài nguyên & Độ trễ Lõi *(Trọng tâm)* | 3 (`1.1`–`1.3`) | `PERF-01`..`10` | Đóng UI sạch 100% WebView2; 0 I/O trên Hook Thread; không spam `schtasks`; 0 rò rỉ GDI/Thread; cuộn 60 FPS |
| **Stage 2** | Kiến trúc 2 Tiến trình, IPC & Phân quyền | 2 (`2.1`–`2.2`) | `ARCH-01`..`04` | Single instance chuẩn; nâng/hạ Admin mượt; UI chạy Medium Integrity kết nối được Core Admin; Startup sạch |
| **Stage 3** | Lưu trữ JSON, Portable & Di chuyển dữ liệu | 2 (`3.1`–`3.2`) | `DATA-01`..`04` | Đọc/ghi đúng `%APPDATA%\AthKey` hoặc Portable; migrate đúng Registry OpenKey cũ; Reset giữ nguyên gõ tắt |
| **Stage 4** | Huy hiệu trạng thái nổi (`FloatingBadge`) | 3 (`4.1`–`4.3`) | `BADGE-01`..`05` | `near-caret` bám đúng dấu nháy đa màn hình; chống nhiễu Smart Switch; ẩn mọi kiểu Fullscreen; sắc nét đa DPI |
| **Stage 5** | Âm báo riêng `V / E` & Kiểm chứng `MediaStore` | 2 (`5.1`–`5.2`) | `AUDIO-01`..`04` | Phát đúng âm `V`/`E` theo mức âm lượng `.mp3`; chặn 100% tệp giả đuôi magic bytes không mất tệp cũ |
| **Stage 6** | Giao diện WebView2, Cá nhân hóa & Quản trị mới | 4 (`6.1`–`6.4`) | `UI-01`..`07` | Đồng bộ Sáng/Tối + 8 màu + DWM; ảnh nền kéo tâm mượt; Sidebar thích ứng; gõ tắt nhiều dòng; Tray hiện đúng `F9` |
| **Stage 7** | Các bản vá lỗi lõi so với OpenKey gốc | 3 (`7.1`–`7.3`) | `FIX-01`..`05` | Giữ nguyên Clipboard HTML/RTF/ảnh/tệp; lưu bền `Bỏ dấu tự do` & `Simple Telex 2`; không xóa nhầm app nền UWP |

---

## Stage 0 — Kiểm Thử Đóng Gói Release & Đo Baseline Nền

### Sub-stage `0.1` — An toàn đóng gói `scripts/build-release.ps1`

*(Đối chiếu dev sub-stage `3.3`, `5.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **BUILD-01** | Bảo vệ bản đang chạy khi khóa tệp nhị phân | 1. Mở `dist\AthKey-Windows-x64\AthKey.exe` cho chạy nền.<br>2. Chạy `.\scripts\build-release.ps1` (không truyền `-StopRunning`). | - Script phát hiện khóa tệp, báo lỗi hướng dẫn rõ ràng và dọn sạch thư mục `.staging` tạm.<br>- Bản đang chạy và thư mục `dist\AthKey-Windows-x64\app\ui-dist\` vẫn nguyên vẹn, không bị xóa trắng giữa chừng. |
| **BUILD-02** | Build trọn gói kèm `-StopRunning -Zip` | 1. Chạy `.\scripts\build-release.ps1 -StopRunning -Zip`. | - Tự đóng tiến trình cũ, build xanh `ui-web`, `AthKey.exe` và `AthKeyUI.exe` (`Release\|x64`).<br>- Xuất đủ `dist\AthKey-Windows-x64\` và `dist\AthKey-Windows-x64.zip`, không còn thư mục `.staging`. |

### Sub-stage `0.2` — Thiết lập mốc Baseline tài nguyên nền

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **BASE-01** | Đo tài nguyên `AthKey.exe` chạy nền độc lập | 1. Khởi chạy `AthKey.exe --silent` từ bản `Release\|x64`.<br>2. Chờ 10 giây rồi ghi nhận `Private_MB`, `WorkingSet_MB`, `Threads`, `GDI objects`. | - Không có bất kỳ tiến trình `AthKeyUI.exe` hay `msedgewebview2.exe` nào khởi chạy kèm.<br>- `AthKey.exe` chiếm RAM nền nhỏ gọn (~5–20 MB), CPU ở trạng thái nghỉ = `0%`. |

---

## Stage 1 — Kiểm Thử Hiệu Năng, Tài Nguyên & Độ Trễ Lõi (Trọng Tâm)

### Sub-stage `1.1` — Hiệu năng bộ nhớ 2 tiến trình & Tốc độ mở WebView2

*(Đối chiếu dev sub-stage `2.1`, `3.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **PERF-01** | Giải phóng 100% RAM giao diện sau khi đóng Bảng điều khiển | 1. Từ trạng thái nền `BASE-01`, mở Bảng điều khiển (`AthKeyUI.exe`).<br>2. Ghi nhận RAM của `AthKeyUI.exe` và các tiến trình `msedgewebview2.exe`.<br>3. Đóng cửa sổ Bảng điều khiển, chờ 2 giây rồi đo lại.<br>4. Lặp lại chu kỳ mở → duyệt qua đủ 5 tab → đóng liên tiếp **10 lần**. | - Sau khi đóng cửa sổ: còn **0 tiến trình** `AthKeyUI.exe` và **0 tiến trình** `msedgewebview2.exe` thuộc bộ gõ.<br>- RAM và GDI handles của `AthKey.exe` sau 10 chu kỳ quay về ngang mức `BASE-01`, không rò rỉ tịnh tiến. |
| **PERF-08** | Thời gian mở cửa sổ, chống chớp trắng & giới hạn tiến trình WebView2 | 1. Đặt giao diện ở chế độ `Tối`, đóng Bảng điều khiển.<br>2. Nhấp đúp icon khay hệ thống để mở lại.<br>3. Quan sát màu nền lúc cửa sổ vừa xuất hiện và kiểm tra command line của `msedgewebview2.exe` trong Task Manager. | - Cửa sổ hiện lên đồng bộ ngay màu tối (`RGB(32, 32, 32)`), **không nháy trắng**.<br>- Dữ liệu cấu hình hiển thị ngay ở khung hình đầu tiên (nhờ prefetch `initial_state`), thời gian mở `< 450 ms`.<br>- Tham số khởi chạy WebView2 có `--renderer-process-limit=1`. |

### Sub-stage `1.2` — Hiệu năng Hook Thread, Debounce I/O & Độ bền Atomic Write

*(Đối chiếu dev sub-stage `1.2`, `4.1`, `4.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **PERF-02** | Zero I/O trên Hook Thread & Debounce lưu Smart Switch (`500 ms`) | 1. Bật `Tự động chuyển V / E theo ứng dụng`, đóng Bảng điều khiển.<br>2. Mở ProcMon lọc `Process Name = AthKey.exe` và `Path` chứa `config.json`.<br>3. Vừa gõ phím liên tục vừa nhấn `Alt + Tab` qua 4 ứng dụng mới trong vòng 1 giây. | - Tốc độ gõ phím mượt tức thì, không trễ hay rơi ký tự.<br>- Không phát sinh lệnh ghi đĩa nào ngay trong lúc gõ hay lúc nhận sự kiện đổi cửa sổ; chỉ có **1 lần ghi duy nhất** xuống `config.json` sau ~`500 ms` ngừng chuyển cửa sổ. |
| **PERF-03** | Chống đơ / mất Hook bàn phím khi cửa sổ đích hoặc IME bị treo | 1. Bật bộ gõ IME Nhật/Trung của Windows hoặc dùng cửa sổ ứng dụng thử nghiệm bị treo (`Not Responding`) đang giữ tiêu điểm.<br>2. Gõ liên tục 20 phím trên cửa sổ treo, sau đó `Alt + Tab` sang Notepad gõ tiếng Việt. | - `SendMessageTimeoutW` (`20 ms`, `SMTO_ABORTIFHUNG`) tự ngắt đúng hạn, không khóa luồng hook.<br>- Windows không tự gỡ `WH_KEYBOARD_LL`; sang Notepad vẫn gõ tiếng Việt có dấu bình thường ngay lập tức. |
| **PERF-04** | Debounce thanh trượt (`140 ms`) & Chặn spam `schtasks.exe` | 1. Bật cả `Khởi động cùng Windows` và `Chạy với quyền Admin`.<br>2. Mở ProcMon lọc `Process Create` (`schtasks.exe`) và `WriteFile` (`config.json`).<br>3. Kéo liên tục trong 3 giây trên các thanh trượt: `Thời gian hiện` (Badge), `Âm lượng âm báo`, và 6 thanh trượt `Tùy chỉnh ảnh nền`. | - Trong suốt lúc kéo: **0 tiến trình** `schtasks.exe` được gọi.<br>- `config.json` chỉ ghi 1 lần sau ~`140 ms` kể từ khi dừng kéo.<br>- Deep-merge giữ nguyên các trường con của `floatingBadge` (`enabled`, `position`, `hideInFullscreen`), không làm mất cờ nào. |
| **PERF-09** | Ghi tệp nguyên tử (`Atomic Write`) khi bị buộc dừng đột ngột | 1. Thao tác bật/tắt cấu hình và lưu gõ tắt liên tục.<br>2. Đúng lúc đang lưu, chạy `taskkill /F /IM AthKey.exe`.<br>3. Kiểm tra nội dung `config.json`, `macros.json` và mở lại `AthKey.exe`. | - Tệp `config.json` và `macros.json` luôn hợp lệ 100% chuẩn JSON UTF-8, không bao giờ bị rỗng `0 byte` hay cụt dòng nhờ cơ chế `.tmp` → `FlushFileBuffers` → `MoveFileExW`. |

### Sub-stage `1.3` — Hiệu năng Đa luồng Âm thanh, Cache GDI/Registry & GPU Cuộn danh sách

*(Đối chiếu dev sub-stage `5.2`, `6A.3`, `6B.3`, `7.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **PERF-05** | Quản lý worker thread `.mp3` tần suất cao & đóng sạch MCI | 1. Chọn tệp `.mp3` dài ~2 giây cho âm báo `V` và `E`, theo dõi cột `Threads` của `AthKey.exe`.<br>2. Nhấn phím tắt đổi `V / E` liên tục **30 lần** trong 3 giây.<br>3. Bấm đổi `V / E` để phát `.mp3` rồi lập tức chọn `Thoát` bộ gõ. | - Số Thread của `AthKey.exe` chỉ tăng tối đa **+1 luồng âm thanh duy nhất** (sau khi MCI khởi tạo lần đầu), không tạo hàng loạt detached threads.<br>- Âm `.mp3` phát đè ngay lượt mới nhất, không dồn hàng đợi 30 tiếng và không khóa luồng phím.<br>- Thoát ứng dụng khi đang phát `.mp3` đóng sạch thiết bị MCI, không treo tiến trình. |
| **PERF-06** | Chống rò rỉ GDI Objects trên `FloatingBadge` & `SystemTray` | 1. Theo dõi cột `GDI objects` của `AthKey.exe` trong Task Manager.<br>2. Nhấn phím tắt đổi `V / E` liên tục **100 lần**. | - Chỉ số `GDI objects` đi ngang ổn định (dao động ≤ 1–2 handle), không tăng dần theo số lần chuyển nhờ tái sử dụng bitmap DIB 32-bit PARGB và cache `HICON`. |
| **PERF-07** | Hiệu năng GPU / FPS cuộn danh sách dài khi bật ảnh nền làm mờ | 1. Chọn một ảnh nền Full HD / 4K và đặt `Làm mờ ảnh = 12px`.<br>2. Nhập bảng gõ tắt có **≥ 200 mục**.<br>3. Cuộn chuột nhanh liên tục lên xuống toàn bộ danh sách Gõ tắt và Ứng dụng. | - Cuộn mượt ở tốc độ khung hình gốc (60+ FPS), không giật lag hay trễ thanh cuộn nhờ đã gỡ `backdrop-filter` lặp trên từng dòng `.data-row`. |
| **PERF-10** | Cache trạng thái Theme hệ thống của `FloatingBadge` (0 Registry I/O lặp) | 1. Đặt giao diện ở chế độ `Hệ thống`.<br>2. Mở ProcMon lọc `Process Name = AthKey.exe` và thao tác `RegOpenKey` / `RegQueryValue` trên nhánh `Personalize`.<br>3. Nhấn phím tắt đổi `V / E` liên tiếp 10 lần. | - Các lần hiện `FloatingBadge` từ lần thứ 2 trở đi **không truy vấn lại Registry** `AppsUseLightTheme` (chỉ đọc lại khi hệ thống phát thông điệp `WM_SETTINGCHANGE`). |

---

## Stage 2 — Kiểm Thử Kiến Trúc 2 Tiến Trình, IPC & Phân Quyền

### Sub-stage `2.1` — Vòng đời tiến trình, Tự khởi chạy nền & Single Instance

*(Đối chiếu dev sub-stage `1.5`, `2.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **ARCH-01** | Tự khởi chạy nền từ UI & Chống chạy trùng bản thể | 1. Thoát hẳn bộ gõ. Mở trực tiếp `app\AthKeyUI.exe`.<br>2. Khi bộ gõ đang chạy, mở tiếp `AthKey.exe` thêm lần nữa từ Windows Explorer. | - Bước 1: `AthKeyUI.exe` tự gọi `AthKey.exe --silent` chạy ngầm và kết nối IPC thành công (`Đang hoạt động`).<br>- Bước 2: Không tạo thêm tiến trình `AthKey.exe` thứ hai; cửa sổ Bảng điều khiển hiện có được đưa lên trước. |

### Sub-stage `2.2` — Nâng/Hạ quyền Admin, Hạ quyền UI, DACL Named Pipe & Khởi động cùng Windows

*(Đối chiếu dev sub-stage `1.3`, `1.5`, `3.1`, `4.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **ARCH-02** | Nâng quyền Admin & Hạ quyền trực tiếp trên giao diện | 1. Chạy AthKey ở quyền thường; mở `PowerShell (Admin)` xác nhận chưa gõ được tiếng Việt.<br>2. Vào tab `Hệ thống`, bật `Chạy với quyền Admin` → đồng ý UAC.<br>3. Gõ tiếng Việt trong `PowerShell (Admin)`.<br>4. Tắt lại `Chạy với quyền Admin` ngay trên tab `Hệ thống`. | - Bước 2–3: `AthKey.exe` khởi động lại ở quyền Admin, `AthKeyUI.exe` tự kết nối lại, hiện nhãn `Admin`, gõ tiếng Việt bình thường trong `PowerShell (Admin)`.<br>- Bước 4: `AthKey.exe` tự hạ quyền khởi động lại về mức thường, gỡ nhãn `Admin` mà không làm đứt giao diện. |
| **ARCH-03** | Hạ quyền Medium Integrity cho UI & DACL Named Pipe theo User SID | 1. Để `AthKey.exe` chạy quyền **Admin**, đóng rồi mở lại Bảng điều khiển từ khay hệ thống.<br>2. Kiểm tra mức `Integrity` của 2 tiến trình trong Process Explorer.<br>3. Mở hộp thoại chọn ảnh nền / xuất file gõ tắt từ UI. | - `AthKey.exe` ở mức `High` Integrity, còn `AthKeyUI.exe` ở mức `Medium` Integrity.<br>- Kết nối Named Pipe `\\.\pipe\OpenKeyIPC_<UserSID>` thông suốt không bị lỗi phân quyền.<br>- Hộp thoại tệp hoạt động dưới quyền user chuẩn và giữ nguyên sandbox của WebView2. |
| **ARCH-04** | Khởi động cùng Windows (Registry vs Task Scheduler) & Dọn khóa OpenKey cũ | 1. Tạo thử giá trị `OpenKey` trong `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.<br>2. Ở quyền thường, bật `Khởi động cùng Windows` → kiểm tra Registry Run & Task Scheduler.<br>3. Bật tiếp `Chạy với quyền Admin` → kiểm tra lại.<br>4. Tắt `Khởi động cùng Windows`. | - Bước 2: Sinh giá trị `AthKey` (`"...AthKey.exe" --silent`) trong Registry Run và tự xóa giá trị `OpenKey` cũ.<br>- Bước 3: Xóa `AthKey` khỏi Registry Run, tạo tác vụ `AthKey` (`ONLOGON`, `Highest`) trong Task Scheduler và xóa task `OpenKey` cũ.<br>- Bước 4: Xóa sạch `AthKey` ở cả hai nơi. |

---

## Stage 3 — Kiểm Thử Lưu Trữ JSON, Portable Mode & Di Chuyển Dữ Liệu

### Sub-stage `3.1` — Lưu trữ chuẩn `%APPDATA%\AthKey` & Chế độ Portable

*(Đối chiếu dev sub-stage `1.2`, `3.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **DATA-01** | Lưu trữ JSON chuẩn tại `%APPDATA%\AthKey` | 1. Chạy `AthKey.exe` tại thư mục không có `config.json`.<br>2. Đổi kiểu gõ, thêm 1 mục gõ tắt, chọn 1 ảnh nền rồi bấm `Mở` ở mục `Thư mục dữ liệu`. | - Mở đúng `%APPDATA%\AthKey` có đủ `config.json`, `macros.json` và thư mục `media\`.<br>- Không ghi rác cấu hình vào Registry. |
| **DATA-02** | Chế độ Portable độc lập | 1. Thoát bộ gõ. Chép bộ chạy sang thư mục riêng (`D:\AthKeyPortable\`), tạo tệp `config.json` chứa `{}` cạnh `AthKey.exe`.<br>2. Mở `AthKey.exe`, thêm gõ tắt và chọn âm báo tùy chỉnh. | - Giao diện hiện chip `Portable` trên Sidebar và mục `Thư mục dữ liệu`.<br>- Toàn bộ `config.json`, `macros.json` và `media\` được lưu ngay tại `D:\AthKeyPortable\`, không đụng tới `%APPDATA%\AthKey`. |

### Sub-stage `3.2` — Tự động Migration từ OpenKey gốc & Khôi phục mặc định

*(Đối chiếu dev sub-stage `1.2`, `6B.3`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **DATA-03** | Chuyển tiếp tự động từ Registry OpenKey cũ | 1. Chuẩn bị dữ liệu mẫu tại `HKCU\SOFTWARE\TuyenMai\OpenKey` (gồm cài đặt, binary `smartSwitchKey` và `macroData` tiếng Việt).<br>2. Xóa `%APPDATA%\AthKey` rồi chạy `AthKey.exe`. | - Tự động chuyển toàn bộ tùy chọn, danh sách ứng dụng Smart Switch và bảng gõ tắt sang `config.json` và `macros.json` chuẩn UTF-8 không lỗi dấu tiếng Việt. |
| **DATA-04** | Khôi phục mặc định xóa Media nhưng giữ nguyên Bảng gõ tắt | 1. Đổi màu chủ đạo, tải lên ảnh nền, tải lên âm báo `V`/`E` và tạo 3 mục gõ tắt.<br>2. Bấm `Đặt lại` ở mục `Khôi phục mặc định` → xác nhận trong hộp thoại. | - Lời cảnh báo khớp thực tế: xóa sạch tệp ảnh nền & âm báo trong `media\` và đưa mọi tùy chọn về mặc định.<br>- Toàn bộ 3 mục gõ tắt trong `macros.json` được **giữ nguyên 100%**. |

---

## Stage 4 — Kiểm Thử Huy Hiệu Trạng Thái Nổi (`FloatingBadge`)

### Sub-stage `4.1` — Định vị `near-caret`, 4 vị trí cố định/chuột & Tự động Live Preview

*(Đối chiếu dev sub-stage `1.4`, `8.2`, `8.4`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **BADGE-01** | Định vị `Gần con trỏ gõ` (`near-caret`) đơn & đa màn hình | 1. Chọn vị trí `Gần con trỏ gõ`.<br>2. Gõ giữa trang Notepad / Word rồi bấm phím tắt đổi `V / E`.<br>3. Đưa dòng gõ xuống sát mép dưới màn hình rồi bấm đổi `V / E`.<br>4. *(Đa màn hình)* Đặt cửa sổ gõ ở Màn hình 1, rê chuột sang Màn hình 2 rồi bấm đổi `V / E`.<br>5. Thử trên ứng dụng tự vẽ caret (canvas không trả Win32 Caret). | - Bước 2: Hiện sát dưới-phải dấu nháy soạn thảo.<br>- Bước 3: Tự lật lên phía trên dòng chữ, không che chữ hay tràn khỏi vùng làm việc.<br>- Bước 4: Luôn hiện trên **Màn hình 1** (cửa sổ đang gõ), không nhảy sang màn hình đặt chuột.<br>- Bước 5: Fallback gần chuột nếu chuột nằm trong cửa sổ đó, hoặc góc dưới-phải của chính màn hình đang gõ. |
| **BADGE-02** | 4 vị trí còn lại & Tự động Live Preview khi chỉnh | 1. Bấm chọn lần lượt `Gần chuột`, `Dưới phải`, `Dưới giữa`, `Trên phải`.<br>2. Kéo thanh trượt `Thời gian hiện` tới `200 ms` rồi nhả chuột; kéo tiếp tới `1200 ms` rồi nhả chuột. | - Ngay khi chọn vị trí hoặc nhả thanh trượt thời gian, huy hiệu tự động bật xem trước đúng vị trí và đúng thời lượng mới. |

### Sub-stage `4.2` — Ngữ cảnh kích hoạt Smart Switch / Sidebar & Toàn màn hình mở rộng

*(Đối chiếu dev sub-stage `8.1`, `8.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **BADGE-03** | Chống nhiễu khi `Alt + Tab` với Smart Switch & khi tắt Badge | 1. Bật Smart Switch (Notepad = `V`, Terminal = `E`).<br>2. Tắt `Hiện khi tự chuyển theo ứng dụng` → `Alt + Tab` qua lại.<br>3. Bật `Hiện khi tự chuyển theo ứng dụng` → `Alt + Tab` qua lại.<br>4. Tắt `Hiện biểu tượng nổi` → bấm nút `V / E` trên Sidebar giao diện. | - Bước 2: Đổi đúng ngôn ngữ & icon khay hệ thống nhưng **không nháy** Floating Badge.<br>- Bước 3: Hiện Floating Badge mỗi khi chuyển giữa 2 ứng dụng khác ngôn ngữ.<br>- Bước 4: Không tự bật Floating Badge khi công tắc chính đã tắt. |
| **BADGE-04** | Tự ẩn trong mọi chế độ Toàn màn hình (`hideInFullscreen`) | 1. Bật `Ẩn khi toàn màn hình`.<br>2. Maximize cửa sổ trình duyệt thông thường → bấm đổi `V / E`.<br>3. Bấm `F11` / xem YouTube Fullscreen / mở game Borderless Windowed hoặc D3D Exclusive / bật trình chiếu PowerPoint → bấm đổi `V / E`. | - Bước 2: Cửa sổ Maximize có thanh tiêu đề vẫn hiện huy hiệu bình thường.<br>- Bước 3: Tự ẩn 100% trong cả D3D Exclusive, Borderless Fullscreen, Video F11 và Presentation Mode. |

### Sub-stage `4.3` — Không cướp Focus, Squircle Per-Monitor DPI, WCAG & Reduced Motion

*(Đối chiếu dev sub-stage `1.4`, `8.3`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **BADGE-05** | Focus, Click-through, Đa DPI & Tôn trọng Windows Reduced Motion | 1. Đang gõ dở từ, bấm đổi `V / E` rồi gõ tiếp ngay; nhấp chuột trực tiếp lên huy hiệu lúc đang hiện.<br>2. Kiểm tra hình ảnh ở mức Scale DPI `100%`, `125%`, `150%` trên cả nền tài liệu trắng `#FFFFFF` và IDE tối `#1E1E1E`.<br>3. Tắt `Animation effects` trong Windows Accessibility rồi bấm đổi `V / E`. | - Bước 1: Không mất focus ô gõ, xuyên chuột hoàn toàn, không hiện trên Taskbar hay `Alt + Tab`.<br>- Bước 2: Hình Squircle `42 DIP` và bóng mờ đa lớp sắc nét, viền chữ `E` tương phản rõ (`≥ 3:1`) trên cả nền sáng lẫn nền tối.<br>- Bước 3: Bật/tắt dứt khoát không chạy hiệu ứng fade `16 ms`. |

---

## Stage 5 — Kiểm Thử Âm Báo Riêng `V / E` & Kiểm Chứng `MediaStore`

### Sub-stage `5.1` — Âm báo độc lập `V / E` & Điều chỉnh âm lượng MCI

*(Đối chiếu dev sub-stage `6B.1`, `6B.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **AUDIO-01** | Phân tách âm báo `V` và `E` riêng biệt | 1. Bật `Âm báo chuyển V / E`.<br>2. Gán `viet.mp3` cho `V` và `eng.mp3` cho `E`; bấm `Nghe thử` từng mục rồi bấm phím tắt đổi `V / E`.<br>3. Bấm `Mặc định` ở mục `E`, giữ nguyên mục `V`. | - Chuyển sang `V` phát đúng `viet.mp3`; chuyển sang `E` phát đúng `eng.mp3`.<br>- Sau bước 3, kênh `V` giữ âm riêng còn kênh `E` quay về âm bíp hệ thống. |
| **AUDIO-02** | Thanh trượt âm lượng trên `.mp3` | 1. Đặt `Âm lượng âm báo` lần lượt ở `100%`, `35%` và `0%`, mỗi mức nhấn đổi `V / E`. | - Ở `35%`, âm `.mp3` (MCI volume) nhỏ đi rõ rệt.<br>- Ở `0%`, im lặng hoàn toàn. |

### Sub-stage `5.2` — Xác thực Magic Bytes, Giới hạn dung lượng & Tương thích ngược

*(Đối chiếu dev sub-stage `6A.2`, `6B.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **AUDIO-03** | Chặn tệp giả đuôi (Magic Bytes) & Vượt kích thước cho phép | 1. Đang có sẵn 1 ảnh nền và 1 âm báo hợp lệ.<br>2. Đổi tên một tệp văn bản `.txt` thành `fake.mp3`, `fake.png` rồi chọn tải lên (và thử nạp tệp `.wav`).<br>3. Thử tải tệp âm thanh `> 5 MB` và ảnh nền `> 15 MB`. | - Tệp giả đuôi hoặc sai định dạng (`.wav`) bị chặn ngay với thông báo không hợp lệ.<br>- Tệp quá nặng bị chặn đúng giới hạn `5 MB` / `15 MB`.<br>- Tệp ảnh nền và âm báo hợp lệ đang dùng trước đó vẫn được bảo toàn. |
| **AUDIO-04** | Tương thích ngược trường `customBeepFile` cũ | 1. Đóng bộ gõ, sửa tay `config.json` chỉ để trường cũ `"customBeepFile"` trỏ tới tệp âm thanh có sẵn trong `media\`, để trống `customBeepVietFile` và `customBeepEngFile`.<br>2. Mở lại `AthKey.exe`. | - `ConfigStore` tự động chuyển tiếp tệp âm thanh cũ sang cả hai trường `V` và `E`, không làm mất âm báo của người dùng nâng cấp từ bản cũ. |

---

## Stage 6 — Kiểm Thử Giao Diện WebView2, Cá Nhân Hóa & Quản Trị Mới

### Sub-stage `6.1` — Chủ đề Sáng/Tối/Hệ thống, 8 Màu chủ đạo & Native DWM

*(Đối chiếu dev sub-stage `2B.1`, `2B.3`, `7.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **UI-01** | Đồng bộ Theme, 8 màu Accent & Khung cửa sổ Win32 | 1. Chuyển đổi giữa `Hệ thống`, `Tối`, `Sáng` và chọn lần lượt 8 màu chủ đạo.<br>2. Để chế độ `Hệ thống` rồi đổi màu ứng dụng Windows (Light ↔ Dark) trong Windows Settings. | - Toàn bộ control trên UI, màu thanh tiêu đề Win32 DWM, icon góc cửa sổ `AthKeyUI`, icon khay hệ thống và `FloatingBadge` đổi màu tức thì.<br>- Tự động cập nhật theo Windows Settings mà không cần khởi động lại. |

### Sub-stage `6.2` — Tùy chỉnh Ảnh nền chuyên sâu & Sidebar thích ứng

*(Đối chiếu dev sub-stage `2B.2`, `6B.3`, `8.4`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **UI-02** | Tùy chỉnh Ảnh nền, Kéo thả tâm hiển thị & Hiệu ứng mờ/phủ | 1. Chọn 1 ảnh nền, thử đủ 4 chế độ `Lấp đầy`, `Vừa khung`, `Kéo giãn`, `Lặp ô`.<br>2. Kéo chuột trực tiếp trên khung xem trước để đổi tâm hiển thị, sau đó nhấp đúp khung xem trước.<br>3. Chỉnh 4 thanh trượt (`Độ phủ`, `Làm mờ`, `Độ trong suốt thẻ`, `Độ sáng`) rồi bấm `Đặt lại thông số`. | - Ảnh nền cửa sổ cập nhật mượt theo thời gian thực.<br>- Ở chế độ `Kéo giãn`, điều khiển vị trí `X/Y` tự khóa.<br>- Nhấp đúp căn giữa về `50% / 50%`; `Đặt lại thông số` khôi phục thông số chuẩn nhưng giữ nguyên ảnh. |
| **UI-03** | Sidebar thu gọn, Responsive Drawer & Điều hướng liên trang | 1. Thu gọn Sidebar, đóng rồi mở lại `AthKeyUI`; rê chuột kiểm tra Tooltip.<br>2. Thu hẹp cửa sổ về kích thước tối thiểu (`560×520 DIP`), mở menu ngăn kéo Sidebar rồi nhấn `Esc`.<br>3. Ở tab `Bộ gõ`, bấm nút `Tùy chỉnh` tại mục `Biểu tượng nổi V / E`. | - Ghi nhớ trạng thái thu gọn, Tooltip hiển thị chuẩn.<br>- Ở kích thước hẹp không bị vỡ bố cục hay tràn ngang; `Esc` đóng ngăn kéo mượt mà.<br>- Nút `Tùy chỉnh` chuyển sang tab `Hệ thống` và tự cuộn đến phần `Biểu tượng nổi`. |

### Sub-stage `6.3` — Quản lý Smart Switch mới & Gõ tắt nâng cấp

*(Đối chiếu dev sub-stage `2.4`, `2B.2`, `7.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **UI-04** | Modal chọn tiến trình đang mở & Đồng bộ realtime Smart Switch | 1. Mở `Chọn ứng dụng` ở tab `Ứng dụng`, tìm kiếm và thêm 1 phần mềm.<br>2. Gõ tay `mspaint` vào ô thêm thủ công rồi nhấn `Thêm`.<br>3. Giữ cửa sổ UI mở, sang ứng dụng khác bấm phím tắt đổi `V / E`. | - Modal lọc bỏ các tiến trình nội bộ/hệ thống (`AthKey`, `ApplicationFrameHost.exe`).<br>- Ô nhập tay tự thêm đuôi `.exe` (`mspaint.exe`).<br>- Bảng danh sách trên UI tự cập nhật tức thì khi đổi ngôn ngữ ở ứng dụng ngoài. |
| **UI-05** | Gõ tắt nhiều dòng, `Ctrl + Enter` & Nhập / Xuất `.json` | 1. Thêm mục gõ tắt có nội dung 3 dòng, bấm `Ctrl + Enter` để lưu rồi thử gõ ngoài Notepad.<br>2. Bấm `Xuất` bảng gõ tắt (kiểm tra tên tệp gợi ý mặc định).<br>3. Sửa danh sách rồi bấm `Nhập` lại tệp `.json` với cả 2 lựa chọn: **Gộp thêm** và **Thay thế toàn bộ**. | - Lưu nhanh bằng `Ctrl + Enter` và bung đủ 3 dòng ngoài Notepad.<br>- Tên tệp xuất mặc định là `AthKeyMacros.json`.<br>- Chế độ **Gộp thêm** và **Thay thế toàn bộ** xử lý chính xác số lượng mục. |

### Sub-stage `6.4` — `HotkeyRecorder`, Tên phím trên System Tray & Danh sách Chromium động

*(Đối chiếu dev sub-stage `1.1`, `2.3`, `5.2`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **UI-06** | Ghi tổ hợp phím & Hiển thị đúng tên phím `F1–F12` trên System Tray | 1. Đặt phím tắt chuyển mã nhanh lần lượt là `F9`, `Ctrl + Shift + F9`, `Ctrl + Shift + Space`.<br>2. Nhấp chuột phải biểu tượng khay hệ thống kiểm tra nhãn `Chuyển mã nhanh`.<br>3. Xóa rỗng phím tắt chuyển mã bằng nút `X`. | - Menu khay hệ thống hiện đúng `[F9]`, `[Ctrl + Shift + F9]`, `[Ctrl + Shift + Space]` (không bị biến `F9` thành chữ `x` hoặc mất phím đơn).<br>- Khi xóa rỗng, tổ hợp phím tắt ngừng bắt sự kiện. |
| **UI-07** | Thêm / Xóa trình duyệt nhân Chromium ngay trên giao diện | 1. Tại tab `Hệ thống` → `Tương thích`, thêm tên một trình duyệt mới (ví dụ `thorium.exe`), thử gõ trên thanh địa chỉ trình duyệt đó.<br>2. Xóa thử vài mục rồi bấm `Mặc định`. | - Áp dụng ngay cơ chế sửa lỗi gợi ý Chromium cho trình duyệt vừa thêm.<br>- Nút `Mặc định` khôi phục đủ 7 trình duyệt mặc định. |

---

## Stage 7 — Kiểm Thử Các Bản Vá Lỗi Lõi So Với OpenKey Gốc

### Sub-stage `7.1` — Bảo toàn Clipboard đa định dạng, ảnh/tệp & Sequence Number

*(Đối chiếu dev sub-stage `1.1`, `5.3`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **FIX-01** | Bảo vệ Clipboard `HTML`/`RTF`, ảnh/tệp và thao tác `Ctrl + C` tức thời | 1. Chọn `Dùng Clipboard để gửi phím` + bật `Khôi phục Clipboard`.<br>2. Copy đoạn văn bản có in đậm, màu chữ, link (`HTML`/`RTF`) → gõ tiếng Việt ở Notepad → dán vào Word.<br>3. Copy 1 ảnh chụp màn hình hoặc 1 tệp trong Explorer → gõ tiếng Việt → nhấn `Ctrl + V` dán ảnh/tệp.<br>4. Gõ tiếng Việt rồi bấm `Ctrl + C` copy nội dung mới ngay lập tức (`< 60 ms`). | - Bước 2: Giữ nguyên vẹn định dạng đậm, màu, link (`HTML`/`RTF`).<br>- Bước 3: Tự động nhận diện dữ liệu non-text để fallback sang gửi từng phím Unicode, **không làm mất ảnh hay tệp đang copy**.<br>- Bước 4: Kiểm tra `GetClipboardSequenceNumber()` giữ lại nội dung vừa `Ctrl + C` mới nhất, không ghi đè ngược dữ liệu cũ. |

### Sub-stage `7.2` — Mở khóa tính năng gõ bị ẩn & Vá lỗi Gõ tắt chế độ Tiếng Anh

*(Đối chiếu dev sub-stage `1.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **FIX-02** | Lưu/nạp bền vững `Bỏ dấu tự do` & `Simple Telex 2` | 1. Bật `Bỏ dấu tự do` và chọn kiểu gõ `Simple Telex 2`.<br>2. Khởi động lại `AthKey.exe` rồi gõ thử bỏ dấu cuối từ (`nguyeenx`, `toois`). | - Tùy chọn được lưu và khôi phục đúng sau khi mở lại (không bị ép cứng về `0`), bỏ dấu cuối từ hoạt động chuẩn. |
| **FIX-04** | Gõ tắt ở chế độ Tiếng Anh (`E`) không bị dư khoảng trắng | 1. Bật `Bật gõ tắt` + `Gõ tắt cả khi tắt tiếng Việt` (`btw` → `by the way`).<br>2. Đổi sang chế độ `E`, mở Notepad gõ `btw` + `Space` + `ok`. | - Xuất đúng `"by the way ok"` với 1 dấu cách duy nhất (không bị lọt dấu cách kép như bản gốc). |

### Sub-stage `7.3` — Vá lỗi Smart Switch đa bảng mã & Gỡ `HWND_BROADCAST` trên UWP

*(Đối chiếu dev sub-stage `1.1`, `4.1`)*

| Mã TC | Hạng mục kiểm thử | Các bước thực hiện | Kỳ vọng đạt chuẩn (Pass Criteria) |
| --- | --- | --- | --- |
| **FIX-03** | Nhớ đúng trạng thái `E` khi ứng dụng dùng bảng mã khác Unicode | 1. Bật Smart Switch + `Tự động nhớ bảng mã theo ứng dụng`.<br>2. Ở Notepad, chọn chế độ **Tiếng Anh (`E`)** và bảng mã **VNI Windows**.<br>3. Chuyển sang cửa sổ khác đang dùng `V` (`Unicode`), sau đó quay lại Notepad. | - Notepad giữ chính xác chế độ **Tiếng Anh (`E`)** và bảng mã **VNI Windows** (không bị bật nhầm sang `V` do lỗi thiếu mặt nạ `& 0x01`). |
| **FIX-05** | Không xóa nhầm ký tự ứng dụng nền khi chuyển vào ứng dụng Store / UWP | 1. Bật `Hỗ trợ ứng dụng Store`.<br>2. Mở Notepad gõ sẵn `"ABC"` (đặt con trỏ sau chữ `C`), rồi nhấp chuyển tiêu điểm qua lại nhiều lần với ứng dụng UWP (`Windows Settings` / `Calculator`). | - Chuỗi `"ABC"` trong Notepad không bị xóa mất ký tự nào (nhờ đã gỡ bỏ hoàn toàn `SendMessage(HWND_BROADCAST, WM_CHAR, VK_BACK)`). |

---

## 3. Checklist Tiến Độ Thực Thi Kiểm Thử Tổng Thể

- [x] **Stage 0 — Kiểm thử đóng gói Release & Đo Baseline nền**
  - [x] `0.1` An toàn đóng gói `scripts/build-release.ps1` (`BUILD-01`, `BUILD-02`)
  - [x] `0.2` Đo mốc Baseline RAM, Threads, GDI Objects của `AthKey.exe` nền (`BASE-01`)
- [x] **Stage 1 — Kiểm thử Hiệu năng, Tài nguyên & Độ trễ Lõi *(Trọng tâm)***
  - [x] `1.1` Giải phóng 100% RAM WebView2 sau 10 chu kỳ & chống chớp trắng mở UI (`PERF-01`, `PERF-08`)
  - [x] `1.2` Zero I/O Hook Thread, chống treo IME, debounce chặn spam `schtasks` & Atomic Write (`PERF-02`, `PERF-03`, `PERF-04`, `PERF-09`)
  - [x] `1.3` Worker thread `.mp3`, chống rò rỉ GDI, cuộn danh sách dài trên ảnh nền mờ & cache Registry theme (`PERF-05`, `PERF-06`, `PERF-07`, `PERF-10`)
- [ ] **Stage 2 — Kiểm thử Kiến trúc 2 Tiến trình, IPC & Phân quyền**
  - [ ] `2.1` Tự khởi chạy nền từ UI & đảm bảo Single Instance (`ARCH-01`)
  - [ ] `2.2` Nâng/hạ quyền Admin, Medium Integrity UI, DACL Named Pipe & Khởi động cùng Windows (`ARCH-02`, `ARCH-03`, `ARCH-04`)
- [ ] **Stage 3 — Kiểm thử Lưu trữ JSON, Portable Mode & Di chuyển dữ liệu**
  - [ ] `3.1` Lưu trữ chuẩn `%APPDATA%\AthKey` & Chế độ Portable cục bộ (`DATA-01`, `DATA-02`)
  - [ ] `3.2` Tự động Migration từ Registry OpenKey gốc & Khôi phục mặc định bảo toàn gõ tắt (`DATA-03`, `DATA-04`)
- [ ] **Stage 4 — Kiểm thử Huy hiệu trạng thái nổi (`FloatingBadge`)**
  - [ ] `4.1` Định vị `near-caret` đa màn hình, 4 vị trí cố định/chuột & Tự động Live Preview (`BADGE-01`, `BADGE-02`)
  - [ ] `4.2` Kiểm soát nhiễu Smart Switch / Sidebar & Tự ẩn Toàn màn hình mở rộng (`BADGE-03`, `BADGE-04`)
  - [ ] `4.3` Không cướp Focus, xuyên chuột, Squircle Per-Monitor DPI, tương phản WCAG & Windows Reduced Motion (`BADGE-05`)
- [ ] **Stage 5 — Kiểm thử Âm báo riêng `V / E` & Kiểm chứng `MediaStore`**
  - [ ] `5.1` Âm báo độc lập `V` / `E` & Thanh trượt âm lượng MCI (`AUDIO-01`, `AUDIO-02`)
  - [ ] `5.2` Chặn tệp giả đuôi qua Magic Bytes, giới hạn dung lượng & tương thích ngược `customBeepFile` (`AUDIO-03`, `AUDIO-04`)
- [ ] **Stage 6 — Kiểm thử Giao diện WebView2, Cá nhân hóa & Quản trị mới**
  - [ ] `6.1` Chủ đề Sáng/Tối/Hệ thống, 8 màu chủ đạo & đồng bộ khung cửa sổ Native DWM (`UI-01`)
  - [ ] `6.2` Tùy chỉnh Ảnh nền kéo tâm hiển thị & Sidebar thích ứng / điều hướng liên trang (`UI-02`, `UI-03`)
  - [ ] `6.3` Modal chọn tiến trình Smart Switch & Gõ tắt nhiều dòng / nhập xuất `.json` (`UI-04`, `UI-05`)
  - [ ] `6.4` `HotkeyRecorder`, định dạng phím tắt `F9` trên System Tray & danh sách Chromium động (`UI-06`, `UI-07`)
- [ ] **Stage 7 — Kiểm thử Các bản vá lỗi lõi so với OpenKey gốc**
  - [ ] `7.1` Bảo toàn Clipboard `HTML`/`RTF`, ảnh/tệp & Sequence Number chống ghi đè (`FIX-01`)
  - [ ] `7.2` Mở khóa `Bỏ dấu tự do`, `Simple Telex 2` & sửa lỗi dư khoảng trắng khi gõ tắt chế độ `E` (`FIX-02`, `FIX-04`)
  - [ ] `7.3` Sửa lỗi bit ngôn ngữ Smart Switch với bảng mã khác Unicode & gỡ `HWND_BROADCAST` trên ứng dụng UWP (`FIX-03`, `FIX-05`)
