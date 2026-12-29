# Thống Kê Chức Năng Bộ Gõ AthKey

Tài liệu này tổng hợp đầy đủ các chức năng hiện có trong bộ gõ tiếng Việt **AthKey** (Windows x64), được đối chiếu trực tiếp từ mã nguồn lõi xử lý tiếng Việt (`engine`), tiến trình nền Win32 (`AthKey.exe` / `AthKeyCore`) và giao diện điều khiển (`AthKeyUI.exe` / `ui-web`).

---

## Bảng Tổng Quan Nhóm Chức Năng

| STT | Nhóm chức năng | Hạng mục chính |
| :---: | --- | --- |
| 1 | **Bộ gõ & Xử lý tiếng Việt** | 2 chế độ ngôn ngữ (`V`/`E`), 4 kiểu gõ, 5 bảng mã, 6 tùy chọn chính tả & dấu, 5 tiện ích gõ nhanh |
| 2 | **Phím tắt & Âm báo** | Bộ ghi tổ hợp phím linh hoạt, âm báo riêng cho `V` và `E` (`.mp3`/`.wav`/`.ogg`), điều chỉnh âm lượng & nghe thử |
| 3 | **Biểu tượng nổi (Floating Badge)** | Huy hiệu `V`/`E` tại 5 vị trí (bám con trỏ gõ, trỏ chuột, góc màn hình), chỉnh thời gian hiện, ẩn toàn màn hình |
| 4 | **Tự chuyển theo ứng dụng (Smart Switch)** | Tự nhớ ngôn ngữ `V`/`E` và bảng mã theo từng `.exe`, chọn từ ứng dụng đang mở hoặc thêm thủ công |
| 5 | **Gõ tắt (Macros)** | Hỗ trợ gõ tắt nhiều dòng, tự khớp chữ hoa, gõ tắt trong chế độ tiếng Anh, nhập/xuất `.json` và `.txt` (UniKey) |
| 6 | **Công cụ chuyển mã Clipboard** | Chuyển đổi qua lại 5 bảng mã (giữ cả HTML & Unicode), 5 chế độ đổi kiểu chữ, bỏ dấu, phím tắt chuyển nhanh |
| 7 | **Tương thích & Gửi phím** | Sửa lỗi gợi ý trình duyệt/Excel, quản lý danh sách trình duyệt Chromium, 2 chế độ gửi phím, bảo toàn Clipboard, hỗ trợ UWP |
| 8 | **Giao diện, Cá nhân hóa & System Tray** | Giao diện Fluent 5 trang, Sáng/Tối/Hệ thống, 8 màu chủ đạo, tùy chỉnh ảnh nền chuyên sâu, menu khay hệ thống đầy đủ |
| 9 | **Hệ thống, Lưu trữ & Kiến trúc** | Khởi động cùng Windows (Registry/Task Scheduler), nâng/hạ quyền Admin trực tiếp, chế độ Portable, di chuyển dữ liệu từ OpenKey |

---

## 1. Bộ Gõ & Xử Lý Tiếng Việt (Lõi Engine)

### Chế độ ngôn ngữ
- Chuyển đổi tức thì giữa chế độ **Tiếng Việt (`V`)** và **Tiếng Anh (`E`)** thông qua phím tắt toàn cục, biểu tượng khay hệ thống hoặc nút bấm trên thanh bên của Bảng điều khiển.

### 4 Kiểu gõ hỗ trợ
1. **Telex**
2. **VNI**
3. **Simple Telex 1**
4. **Simple Telex 2**

### 5 Bảng mã hỗ trợ
1. **Unicode dựng sẵn** *(mặc định, khuyến nghị)*
2. **TCVN3 (ABC)**
3. **VNI Windows**
4. **Unicode tổ hợp**
5. **Vietnamese locale CP 1258**

### Quy tắc đặt dấu & Kiểm tra chính tả
- **Đặt dấu kiểu mới:** Đặt dấu thanh theo quy tắc mới (`oà, uý` thay vì `òa, úy`).
- **Bỏ dấu tự do:** Cho phép gõ dấu thanh ở bất kỳ vị trí nào trong từ thay vì bắt buộc gõ ngay sau nguyên âm.
- **Kiểm tra chính tả:** Kiểm tra cấu trúc âm tiết tiếng Việt để tránh bỏ dấu nhầm khi gõ từ tiếng Anh.
- **Khôi phục từ sai:** Tự động hoàn trả lại chuỗi phím gốc nếu phát hiện từ vừa gõ không đúng quy tắc chính tả tiếng Việt.
- **Cho phép phụ âm đầu `z, w, j, f`:** Hỗ trợ bỏ dấu tiếng Việt cho tên riêng và từ vay mượn ngay cả khi đang bật kiểm tra chính tả.
- **Tạm tắt kiểm tra chính tả bằng `Ctrl`:** Nhấn nhả phím `Ctrl` để tạm thời bỏ qua kiểm tra chính tả cho từ đang gõ.

### Tiện ích gõ nhanh & Hỗ trợ soạn thảo
- **Gõ nhanh Telex:** Gõ lặp phụ âm để tạo phụ âm ghép (`cc → ch`, `gg → gi`, `kk → kh`, `nn → ng`, `qq → qu`, `pp → ph`, `tt → th`).
- **Gõ tắt phụ âm đầu:** Chuyển nhanh `f → ph`, `j → gi`, `w → qu`.
- **Gõ tắt phụ âm cuối:** Chuyển nhanh `g → ng`, `h → nh`, `k → ch`.
- **Viết hoa đầu câu:** Tự động viết hoa chữ cái đầu tiên sau dấu kết thúc câu.
- **Tạm tắt bộ gõ bằng `Alt`:** Nhấn nhả phím `Alt` để tạm tắt xử lý tiếng Việt cho từ tiếp theo.

### Nhận diện ngữ cảnh nhập liệu thông minh
- **Nhường quyền cho bộ gõ IME khác:** Tự động bỏ qua xử lý phím khi phát hiện cửa sổ IME đang mở (ví dụ khi gõ tiếng Nhật, tiếng Trung, tiếng Hàn), dùng `SendMessageTimeout` để không bị treo khi ứng dụng đích phản hồi chậm.
- **Làm mới phiên gõ tự động:** Tự động ngắt từ hiện tại khi người dùng nhấp chuột đổi vị trí con trỏ hoặc chuyển sang cửa sổ khác.
- **Đồng bộ xóa ký tự đa byte:** Theo dõi độ dài từng ký tự để gửi số lần `Backspace` chính xác trên các bảng mã tổ hợp 2 ký tự (VNI Windows, Unicode tổ hợp) và đồng bộ trạng thái thực của phím `Caps Lock`.

---

## 2. Phím Tắt & Âm Báo Chuyển Chế Độ

### Bộ ghi phím tắt (`HotkeyRecorder`)
- Cho phép ghi trực tiếp tổ hợp phím bằng bàn phím:
  - Tổ hợp chỉ gồm các phím bổ trợ (ví dụ `Ctrl + Shift`, `Alt + Shift`).
  - Tổ hợp phím bổ trợ (`Ctrl`, `Alt`, `Win`, `Shift`) kết hợp với phím chữ (`A–Z`), phím số (`0–9`), phím chức năng (`F1–F12`), `Space`, `Tab`, `Enter` hoặc các phím dấu câu.
- Hỗ trợ nhấn `Esc` để hủy thao tác ghi, nút **Khôi phục mặc định**, và nút **Xóa phím tắt** (đối với phím tắt chuyển mã nhanh).
- **Phím tắt chuyển `V / E`:** Mặc định `Ctrl + Shift`.
- **Phím tắt chuyển mã nhanh Clipboard:** Mặc định `Ctrl + Shift + F9` (cho phép để trống nếu không sử dụng).

### Hệ thống âm báo chuyển `V / E`
- **Bật / tắt âm báo** mỗi khi chuyển đổi chế độ gõ.
- **Âm báo tùy chỉnh riêng biệt cho `V` và `E`:**
  - Thiết lập tệp âm thanh riêng khi **bật Tiếng Việt (`V`)** và khi **tắt Tiếng Việt (`E`)**.
  - Hỗ trợ định dạng `.mp3`, `.wav`, `.ogg` (dung lượng tối đa `5 MB`), kiểm tra chữ ký tệp thực tế (magic bytes) và xác thực giải mã trước khi lưu để chặn tệp hỏng hoặc sai định dạng.
- **Phát độ trễ thấp & Điều chỉnh âm lượng độc lập:** Giải mã sẵn bộ đệm PCM cho 2 âm báo `V` / `E` trong RAM (tự động nạp trước lúc khởi động) và phát qua WASAPI (`miniaudio`, tự nghỉ khi không phát), kết hợp thanh trượt âm lượng từ `0%` đến `100%` (bước `5%`) không gây trễ luồng gõ phím.
- **Nghe thử & Khôi phục:** Hỗ trợ nút **Nghe thử** trực tiếp từng âm báo và nút **Mặc định** để quay về âm báo chuẩn của hệ thống.

---

## 3. Biểu Tượng Trạng Thái Nổi (Floating Badge `V / E`)

- Hiển thị huy hiệu nổi `V` / `E` sắc nét bằng GDI+ premultiplied ARGB mỗi khi chuyển ngôn ngữ gõ, tự động đồng bộ theo **Màu chủ đạo**, **Chế độ Sáng / Tối** và **tỷ lệ DPI riêng của từng màn hình (Per-Monitor DPI)**.
- **5 vị trí hiển thị tùy chọn:**
  1. **Gần con trỏ gõ:** Tự động xác định tọa độ Caret trong cửa sổ đang soạn thảo, tự động lật hướng hiển thị khi sát mép màn hình và dự phòng sang vị trí trỏ chuột nếu ứng dụng không công khai Caret chuẩn.
  2. **Gần chuột:** Hiển thị ngay cạnh vị trí con trỏ chuột hiện tại.
  3. **Dưới phải:** Góc dưới bên phải vùng làm việc của màn hình.
  4. **Dưới giữa:** Giữa cạnh dưới vùng làm việc của màn hình.
  5. **Trên phải:** Góc trên bên phải vùng làm việc của màn hình.
- **Tùy chỉnh hành vi hiển thị:**
  - **Thời gian hiện:** Tùy chỉnh từ `160 ms` đến `1500 ms` (mặc định `480 ms`, bước `20 ms`).
  - **Hiện khi tự chuyển theo ứng dụng:** Tùy chọn bật/tắt việc hiện biểu tượng nổi khi Smart Switch tự đổi ngôn ngữ lúc chuyển cửa sổ.
  - **Ẩn khi toàn màn hình:** Tự động không hiển thị khi đang chơi game D3D toàn màn hình, xem video toàn màn hình hoặc trình chiếu.
  - **Tôn trọng cài đặt chuyển động Windows:** Có hiệu ứng fade-in / fade-out mượt mà và tự tắt hiệu ứng chuyển động nếu người dùng tắt hiệu ứng hoạt ảnh trong Windows.
  - **Không gây gián đoạn thao tác:** Cửa sổ nổi xuyên chuột (`click-through`), không cướp tiêu điểm bàn phím (`no-activate`), không xuất hiện trên Taskbar hay `Alt + Tab`, có nút **Xem thử** ngay trong cài đặt.

---

## 4. Tự Động Chuyển Chế Độ Theo Ứng Dụng (Smart Switch)

- **Tự động chuyển `V / E` theo ứng dụng:** Ghi nhớ chế độ Tiếng Việt hoặc Tiếng Anh riêng cho từng tệp thực thi (`.exe`). Khi chuyển qua lại giữa các phần mềm (ví dụ `Code.exe` dùng `E`, `WINWORD.EXE` dùng `V`), bộ gõ tự động áp dụng đúng trạng thái đã lưu.
- **Tự học khi người dùng đổi ngôn ngữ:** Khi người dùng bấm chuyển `V / E` trong một ứng dụng đang mở, AthKey tự động lưu và cập nhật trạng thái mới cho ứng dụng đó theo thời gian thực.
- **Tự động nhớ bảng mã theo ứng dụng:** Cho phép mỗi phần mềm gắn với một bảng mã riêng (ví dụ trình duyệt dùng Unicode, phần mềm kế toán/thiết kế cũ dùng TCVN3 hoặc VNI Windows).
- **Quản lý danh sách ứng dụng trực quan:**
  - **Chọn từ ứng dụng đang mở:** Hộp thoại liệt kê các tiến trình có cửa sổ đang chạy kèm tiêu đề cửa sổ, hỗ trợ tìm kiếm nhanh và làm mới danh sách.
  - **Thêm thủ công:** Nhập tên tệp `.exe` bất kỳ (tự động bổ sung đuôi `.exe` nếu thiếu).
  - **Tìm kiếm & Chỉnh sửa nhanh:** Lọc danh sách theo tên ứng dụng, bấm nút `V`/`E` để đảo ngôn ngữ, chọn lại bảng mã từ danh sách thả xuống hoặc xóa ứng dụng khỏi danh sách.
  - **Lọc tiến trình hệ thống:** Tự động loại trừ `explorer.exe`, `ApplicationFrameHost.exe` và chính các tiến trình của bộ gõ để tránh ghi nhận nhầm khi thao tác trên thanh tác vụ hoặc khay hệ thống.

---

## 5. Gõ Tắt (Macros)

### Tùy chọn hoạt động
- **Bật / tắt gõ tắt:** Tự động thay thế từ viết tắt bằng nội dung đầy đủ khi gõ phím cách (`Space`) hoặc dấu câu.
- **Gõ tắt cả khi tắt tiếng Việt:** Cho phép sử dụng bảng gõ tắt ngay cả khi bộ gõ đang ở chế độ Tiếng Anh (`E`).
- **Tự viết hoa (`Auto Caps`):** Tự động biến đổi kiểu hoa/thường của nội dung thay thế khớp với cách gõ từ tắt (ví dụ: `btw → by the way`, `Btw → By the way`, `BTW → BY THE WAY`).

### Quản lý & Nhập / Xuất dữ liệu
- **Hỗ trợ nội dung nhiều dòng:** Ô nhập nội dung gõ tắt cho phép xuống dòng để tạo đoạn văn bản mẫu, hỗ trợ tổ hợp `Ctrl + Enter` để lưu nhanh.
- **Thêm, sửa, xóa & tìm kiếm tức thì:** Cho phép sửa cả từ viết tắt lẫn nội dung thay thế, tìm kiếm theo thời gian thực trên cả cột từ tắt và cột nội dung.
- **Nhập / Xuất bảng gõ tắt đa định dạng:**
  - Hỗ trợ tệp `.json` (định dạng chuẩn của AthKey) và tệp `.txt` (tương thích định dạng bảng gõ tắt của UniKey / OpenKey).
  - Khi nhập tệp, hộp thoại xác nhận cho phép chọn **Gộp thêm** vào danh sách hiện có hoặc **Thay thế toàn bộ** danh sách cũ.

---

## 6. Công Cụ Chuyển Mã & Xử Lý Văn Bản Qua Clipboard

- **Chuyển đổi giữa 5 bảng mã:** Chuyển mã văn bản trong Clipboard từ bảng mã nguồn sang bảng mã đích bất kỳ, có nút **Đảo chiều** nhanh giữa nguồn và đích.
- **Bảo toàn định dạng văn bản HTML:** Xử lý chuyển mã đồng thời trên cả định dạng văn bản thuần (`CF_UNICODETEXT`) và định dạng giàu HTML (`CF_HTML`) nếu có trong Clipboard.
- **5 chế độ chuyển đổi kiểu chữ:**
  1. **Giữ nguyên**
  2. **IN HOA** (toàn bộ chữ hoa)
  3. **chữ thường** (toàn bộ chữ thường)
  4. **Hoa đầu câu**
  5. **Hoa Mỗi Từ**
- **Bỏ dấu tiếng Việt:** Tùy chọn loại bỏ toàn bộ dấu tiếng Việt để chuyển thành văn bản không dấu.
- **Kích hoạt linh hoạt:**
  - Bấm nút **Chuyển mã ngay** trong trang Chuyển mã.
  - Chọn **Chuyển mã nhanh** từ menu chuột phải khay hệ thống.
  - Nhấn **Phím tắt chuyển mã nhanh** toàn cục ở bất kỳ ứng dụng nào (kèm tùy chọn **Không thông báo khi xong** để ẩn hộp thoại báo hoàn tất).

---

## 7. Tương Thích Ứng Dụng & Phương Thức Gửi Phím

### Xử lý lỗi gợi ý tự động (Autocomplete)
- **Sửa lỗi dấu gợi ý:** Khắc phục lỗi nhảy chữ, đúp ký tự trên thanh địa chỉ trình duyệt và ô nhập liệu có gợi ý tự động như Microsoft Excel.
- **Sửa lỗi chuyên biệt trên trình duyệt Chromium:** Áp dụng cơ chế chọn lùi ký tự tối ưu cho các trình duyệt nhân Chromium.
- **Quản lý danh sách trình duyệt tùy biến:**
  - Danh sách mặc định gồm 7 trình duyệt: `chrome.exe`, `msedge.exe`, `brave.exe`, `coccoc.exe`, `opera.exe`, `vivaldi.exe`, `arc.exe`.
  - Cho phép người dùng **thêm** tên tệp trình duyệt mới, **xóa** từng mục hoặc bấm **Mặc định** để khôi phục danh sách gốc ngay trên giao diện.

### Phương thức gửi phím & Bảo vệ Clipboard
- **2 chế độ gửi phím:**
  - **Từng phím (`SendInput` Unicode):** Chế độ mặc định được khuyên dùng, ổn định và không can thiệp Clipboard.
  - **Dùng Clipboard để gửi phím:** Dành cho các phần mềm đặc thù chặn sự kiện gõ phím Unicode trực tiếp.
- **Khôi phục & Bảo toàn Clipboard thông minh:**
  - Tự động sao lưu và hoàn trả dữ liệu Clipboard trước đó sau khi dán ký tự (bảo toàn cả 3 định dạng `Unicode Text`, `HTML`, `RTF` với ngưỡng an toàn tối đa `8 MB`).
  - Nếu phát hiện Clipboard đang chứa dữ liệu phi văn bản (hình ảnh Bitmap/DIB, tệp đang sao chép `CF_HDROP`, Metafile), bộ gõ tự động chuyển sang gửi phím Unicode trực tiếp để không làm mất ảnh hoặc tệp của người dùng.
- **Hỗ trợ ứng dụng Windows Store (Metro / UWP):** Bổ sung cơ chế gửi thông điệp xóa ký tự tương thích với `ApplicationFrameHost.exe`.

---

## 8. Giao Diện Điều Khiển, Cá Nhân Hóa & Khay Hệ Thống

### Giao diện Bảng điều khiển (Fluent Design)
- **Bố cục 5 trang chuyên biệt:** `Bộ gõ`, `Ứng dụng`, `Gõ tắt`, `Chuyển mã`, `Hệ thống`.
- **Thanh điều hướng bên trái (Sidebar) thích ứng:**
  - Hỗ trợ thu gọn thành thanh biểu tượng (ghi nhớ trạng thái thu gọn), tự động chuyển sang dạng ngăn kéo trượt (overlay drawer) khi thu hẹp chiều ngang cửa sổ, tích hợp hệ thống chú thích nổi (Tooltip).
  - Tích hợp nút bấm đổi nhanh `V / E`, công tắc chuyển nhanh chế độ tối, đèn báo trạng thái kết nối với tiến trình nền và huy hiệu `Admin` / `Portable`.
- **Thông báo phản hồi (Toast Banner):** Hiển thị thông báo trạng thái ngắn gọn ngay trong cửa sổ mỗi khi hoàn tất thao tác.

### Chủ đề & 8 màu chủ đạo
- **3 chế độ giao diện:** `Theo hệ thống`, `Tối`, `Sáng` — đồng bộ đồng nhất từ nội dung giao diện, thanh tiêu đề cửa sổ Win32 (DWM Immersive Dark Mode), biểu tượng cửa sổ, biểu tượng khay hệ thống cho tới Floating Badge.
- **8 tông màu chủ đạo (Accent Color):**
  - `Xanh dương`, `Xanh ngọc`, `Xanh lá`, `Tím`, `Hồng`, `Đỏ`, `Cam`, `Trung tính`.

### Tùy chỉnh ảnh nền cửa sổ cài đặt
- Hỗ trợ chọn tệp ảnh `.png`, `.jpg`, `.jpeg`, `.webp`, `.bmp` (tối đa `15 MB`, có kiểm tra magic bytes).
- **4 kiểu hiển thị:** `Lấp đầy (Cover)`, `Vừa khung (Contain)`, `Kéo giãn (Fill)`, `Lặp ô (Tile)`.
- **Chọn tâm hiển thị trực quan:** Kéo thả trực tiếp điểm tâm trên khung xem trước mô phỏng giao diện (nhấp đúp để căn giữa `50% / 50%`) hoặc chỉnh thanh trượt tọa độ **Ngang (X)** và **Dọc (Y)** (`0% – 100%`).
- **4 thanh tinh chỉnh hiệu ứng thời gian thực:**
  - **Độ phủ nền:** `0% – 90%`
  - **Làm mờ ảnh (Blur):** `0px – 24px`
  - **Độ trong suốt thẻ nội dung:** `35% – 100%`
  - **Độ sáng ảnh:** `30% – 160%`
- Hỗ trợ nút **Đặt lại thông số** về cấu hình ảnh nền chuẩn và nút **Gỡ ảnh**.

### Khay hệ thống (System Tray)
- **Thao tác chuột nhanh:** Nhấp chuột trái để đổi `V / E`; nhấp đúp chuột trái để mở Bảng điều khiển; nhấp chuột phải để mở menu ngữ cảnh.
- **Biểu tượng động & Biểu tượng xám:** Mặc định vẽ động icon `V / E` đồng bộ theo màu chủ đạo và giao diện Sáng/Tối; hỗ trợ tùy chọn **Biểu tượng khay màu xám** tối giản.
- **Tự phục hồi khi Explorer khởi động lại:** Tự động đăng ký lại biểu tượng khay hệ thống khi nhận sự kiện `TaskbarCreated`.
- **Menu chuột phải đầy đủ:**
  - Bật/tắt nhanh: `Bật Tiếng Việt`, `Bật kiểm tra chính tả`, `Bật loại trừ ứng dụng thông minh`, `Bật gõ tắt`.
  - Mở nhanh đúng trang chức năng: `Cấu hình gõ tắt...`, `Công cụ chuyển mã...`, `Bảng điều khiển...`, `Giới thiệu AthKey`.
  - Thực thi tức thì: `Chuyển mã nhanh` (tự động hiển thị kèm tổ hợp phím tắt hiện tại), chọn nhanh 1 trong 4 kiểu gõ, chọn nhanh 1 trong 5 bảng mã hoặc `Thoát`.

---

## 9. Quản Lý Hệ Thống, Lưu Trữ Dữ Liệu & Kiến Trúc Vận Hành

### Khởi động & Quyền Quản trị viên (Administrator)
- **Khởi động cùng Windows thông minh:**
  - Khi không bật quyền Admin: đăng ký khởi chạy ngầm (`--silent`) trong Registry `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.
  - Khi bật quyền Admin: tự động đăng ký tác vụ trong **Windows Task Scheduler** (`schtasks /sc onlogon /rl highest`) để khởi chạy quyền cao nhất khi đăng nhập mà không làm bật hộp thoại hỏi quyền UAC mỗi lần mở máy, đồng thời tự dọn khóa khởi động OpenKey cũ.
- **Nâng / Hạ quyền Admin trực tiếp từ giao diện:**
  - Tùy chọn **Chạy với quyền Admin** giúp gõ tiếng Việt trong các trò chơi và phần mềm chạy quyền Quản trị viên.
  - Khi bật hoặc tắt tùy chọn này, AthKey tự động khởi động lại tiến trình nền sang mức quyền mới và tự động kết nối lại cửa sổ giao diện đang mở mà không cần thao tác thủ công.
- **Hạ quyền an toàn cho tiến trình giao diện:** Khi `AthKey.exe` chạy ở quyền Admin, `ProcessLauncher` tự động mở `AthKeyUI.exe` ở mức **Medium Integrity** để bảo toàn cơ chế sandbox của WebView2 và tránh lỗi phân quyền trong hộp thoại mở/lưu tệp.
- **Mở cài đặt khi khởi động:** Tùy chọn tự hiển thị Bảng điều khiển mỗi khi mở ứng dụng (khi chạy ngầm `--silent` lúc đăng nhập sẽ chỉ hiện nhanh Floating Badge báo trạng thái).

### Lưu trữ dữ liệu, Chế độ Portable & Chuyển tiếp
- **Lưu trữ tệp JSON an toàn (Atomic Write):**
  - Toàn bộ cài đặt (`config.json`), bảng gõ tắt (`macros.json`) và tệp âm thanh/ảnh nền (`media/`) được lưu gọn trong `%APPDATA%\AthKey\`, không ghi dữ liệu cấu hình rác vào Registry.
  - Mọi thao tác ghi tệp đều đi qua tệp tạm `.tmp` kết hợp `FlushFileBuffers` và `MoveFileExW` để chống hỏng tệp cấu hình khi mất điện hoặc tắt máy đột ngột.
- **Chế độ Portable:** Khi có tệp `config.json` nằm cùng thư mục với `AthKey.exe`, bộ gõ tự động chuyển sang chế độ Portable (hiển thị nhãn `Portable` trên giao diện) và lưu toàn bộ cấu hình, bảng gõ tắt cùng thư mục `media/` ngay tại thư mục ứng dụng.
- **Tự động chuyển dữ liệu từ OpenKey cũ:** Trong lần chạy đầu tiên nếu chưa có `config.json`, AthKey tự động đọc và chuyển đổi toàn bộ thiết lập, danh sách Smart Switch và bảng gõ tắt từ Registry (`HKCU\SOFTWARE\TuyenMai\OpenKey`) hoặc thư mục cấu hình cũ sang định dạng mới.
- **Quản trị dữ liệu nhanh:**
  - Nút **Mở** thư mục dữ liệu trực tiếp trong Windows Explorer.
  - Nút **Khôi phục mặc định** (có hộp thoại xác nhận): đặt lại toàn bộ thiết lập gõ, giao diện, phím tắt, tương thích và xóa ảnh nền/âm báo tải lên, nhưng **giữ nguyên bảng gõ tắt** của người dùng.
  - Nút **Thoát bộ gõ** (có hộp thoại xác nhận): đóng an toàn cả giao diện và tiến trình gõ nền.

### Kiến trúc vận hành 2 tiến trình
- **Tách rời bộ gõ nền và giao diện:**
  - `AthKey.exe` chạy nền siêu nhẹ với Win32 thuần, đảm nhận hook bàn phím (`WH_KEYBOARD_LL`), Raw Input chuột và sự kiện chuyển cửa sổ (`EVENT_SYSTEM_FOREGROUND`) mà không gánh bộ nhớ của giao diện.
  - `AthKeyUI.exe` sử dụng WebView2 + React 19 chỉ khởi chạy khi người dùng mở Bảng điều khiển và giải phóng hoàn toàn RAM ngay khi đóng cửa sổ.
  - Nếu người dùng chạy trực tiếp `AthKeyUI.exe` khi bộ gõ nền chưa mở, giao diện sẽ tự động khởi chạy `AthKey.exe --silent` ở phía sau.
- **Giao tiếp Named Pipe IPC bảo mật & Không chặn luồng gõ:**
  - Hai tiến trình giao tiếp qua Named Pipe gắn với SID của người dùng hiện tại và bảo vệ bằng DACL riêng.
  - Toàn bộ thao tác đọc/ghi đĩa, giải mã/phát âm thanh tùy chỉnh và truyền thông điệp IPC đều tách khỏi luồng xử lý phím (Zero I/O trên Hook Thread), đảm bảo việc gõ phím luôn mượt và không bị khựng.
