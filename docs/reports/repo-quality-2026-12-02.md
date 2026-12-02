# Đánh giá chất lượng libgomo

Ngày 2026-12-02, mã nguồn tại commit `517f387`. Phạm vi gồm thư viện C++23, gomo-cli,
kiểm thử, tích hợp CMake và tài liệu cho người dùng thư viện.

## Kết luận

Kiến trúc và khả năng kiểm thử tốt cho một thư viện trước bản phát hành đầu tiên.
Các rủi ro lớn nhất nằm ở hợp đồng vòng đời và I/O. Ứng dụng có thể treo khi đóng hai
engine qua callback, và deadline có thể bị trì hoãn khi engine ngừng đọc stdin.
Các kiểm tra hồi quy hiện tại cũng chưa bao quát tính hợp lệ của nước đi trên ô WALL.

## Phát hiện theo mức ưu tiên

| Mức | Phát hiện | Bằng chứng |
| --- | --- | --- |
| Cao | Đóng một `ProcessTransport` từ callback `onClosed` của transport khác có thể deadlock. | Chạy hai transport với `/bin/sleep 1`, rồi gọi `outer.close()` từ luồng điều khiển. Callback của outer in log trước khi gọi `inner.close()`. Lệnh dừng do timeout sau 3 giây, mã thoát 124. Outer giữ mutex tĩnh trong lúc join luồng đọc, còn callback cần chính mutex đó để join inner. [ProcessTransport::close](../../src/process/process_transport.cpp#L164) |
| Cao | Deadline mất tác dụng khi ghi vào stdin bị chặn. | Chạy `/bin/sleep 2` làm child không đọc stdin, giữ encoder Gomocup mặc định và gửi bàn 256×256 đã đi hết 128 hàng đầu. Với `turnTime=20ms` và `grace=20ms`, search vẫn chưa trả về và chưa có terminal event sau 400 ms. Một encoder tùy chỉnh gửi một dòng 2 MiB cho cùng kết quả. Đóng transport từ luồng điều khiển giải phóng phép ghi. Watchdog gọi `stop()` đồng bộ, qua cùng mutex ghi mà search đang giữ. [Watchdog](../../src/engine/deadline_engine.cpp#L207), [GomocupEngine::stop](../../src/gomocup/gomocup_engine.cpp#L89), [ghi vào pipe](../../src/process/process_transport.cpp#L138) |
| Trung bình | Gomocup phát `BestMoveEvent` cho ô WALL. | Tạo bàn 15×15 với `blocked={{7,7}}`, dùng encoder tùy chỉnh và transport giả trả `7,7`. Sink nhận `BestMoveEvent` trong khi `Position::play({7,7})` trả lỗi. Adapter kiểm tra ô ngoài bàn và ô đã có quân, còn `Position::play` kiểm tra thêm ô bị chặn. Handoff đã ghi nhận lỗi này. [Kiểm tra ở adapter](../../src/gomocup/gomocup_engine.cpp#L145), [kiểm tra ở core](../../src/core/position.cpp#L48) |
| Trung bình | Build mặc định từ source kéo theo các target kiểm thử. | Cấu hình với `-DBUILD_TESTING=OFF` báo biến không được dùng. `ninja -n` vẫn liệt kê bước link `gomo_core_tests` và các executable kiểm thử khác trong build mặc định. CMake thêm thư mục tests vô điều kiện. [CMake gốc](../../CMakeLists.txt#L113), [hướng dẫn tích hợp từ source](../../README.md#L20) |
| Trung bình | Phạm vi nền tảng và engine thật hẹp hơn phạm vi API. | Repo không có cấu hình CI được theo dõi trong Git. Guide xác nhận Linux, còn CMake bật process transport trên mọi nền tảng `UNIX` dù cần các API như `pipe2`, `sigtimedwait` và `posix_spawn_file_actions_addchdir_np`. Suite live có Rapfi, còn GTP và KataGomo dùng phản hồi mô phỏng. [Điều kiện CMake](../../CMakeLists.txt#L86), [guide](../guide/developer-guide.tex#L202), [trạng thái hỗ trợ](../../README.md#L164) |
| Thấp | Hướng dẫn agent và README đã lệch so với repo. | `AGENTS.md` nói chưa có mã nguồn hoặc build system và chưa có lint, trong khi CMake đã có các target và CTest chạy kiểm tra style. Bảng target trong README thiếu `gomo::profile`. [AGENTS.md](../../AGENTS.md#L7), [README](../../README.md#L106), [kiểm tra style](../../tests/CMakeLists.txt#L305) |

## Điểm mạnh và giới hạn

- `EnginePort` và `Transport` giữ phần model tách khỏi I/O. Các ứng dụng có thể đổi protocol
  hoặc transport, cài parser và encoder riêng, hay dùng `gomo::profile` để khai báo phần mở
  rộng. CMake thể hiện các dependency và repo có kiểm tra ranh giới. [Kiến trúc](../design/architecture.md)
- Parser có fixture cho các biến thể Gomocup và GTP, tầng token có kiểu, fallback
  `UnparsedEvent` giữ dữ liệu gốc, và các bài đối chiếu với parser cũ hỗ trợ phát hiện hồi quy.
  Kiểm tra `ctest_coverage` đối chiếu việc đăng ký case doctest vào CTest. [Cấu hình test](../../tests/CMakeLists.txt)
- Trạng thái search, command queue và teardown phân tán giữa adapter, decorator và
  transport. Các quy tắc ownership và callback được viết trong header và guide, song hai
  ca treo đã tái hiện cho thấy thứ tự giữ lock và join vẫn cần được kiểm tra bằng test hành vi.
  [DeadlineEngine](../../include/gomo/engine/deadline_engine.hpp), [vòng đời](../design/architecture.md#session-lifecycle)
- Tầng framing giữ toàn bộ body đến khi kết thúc hoặc reset. Transport giới hạn độ dài
  từng dòng, còn số dòng trong một frame chưa có giới hạn. Đây là rủi ro về bộ nhớ khi
  engine liên tục gửi body mà thiếu dòng đóng, suy ra từ code. [Framer::feed](../../src/parse/frame.cpp#L85)

## Thứ tự ưu tiên

1. Sửa hai lỗi treo và bổ sung test hồi quy ở transport và adapter. Ca deadline cần bao quát
   một pipe đầy và một engine còn sống nhưng không đọc lệnh.
2. Dùng cùng tiêu chí hợp lệ của nước đi cho core và adapter, rồi kiểm thử với layout có WALL.
3. Đưa các lệnh kiểm tra hiện có vào CI và xác minh với KataGomo thật ở cả hai chế độ
   trước khi mở rộng cam kết hỗ trợ giao thức và nền tảng.

## Kiểm chứng

- Môi trường kiểm tra là Linux x86-64, GCC 15.2.0, CMake 4.2.3 và clang-format 21.1.8.
  Smoke, kiểm tra dependency của core và CLI, và kiểm tra harness đều đạt.
- Debug đạt 351 mục, gồm build Release có `-Werror` và test tích hợp với
  `find_package(libgomo)`. Trong lần chạy mặc định, bảy mục live được bỏ qua.
  Release đạt 350 mục khi bỏ mục build Release đã chạy từ Debug, và cũng bỏ qua bảy mục live.
- ThreadSanitizer đạt 22/22 mục đã chọn cho process transport, deadline và teardown
  (`ctest --preset tsan -R '^(proc|live0[24]|dead[123])'`).
- Bảy mục CTest live đều qua khi cung cấp Rapfi V2 và Rapfi V3. Kiểm tra trực tiếp bằng
  `gomo-cli --batch --json` với Rapfi V2 trả về một bản ghi `bestmove` và mã thoát 0.
- Các ca tái hiện lỗi chạy bằng chương trình C++ tạm dùng public API và thư viện build từ
  repo. Chúng chưa trở thành test hồi quy được commit. Kiểm tra trên máy này dùng Rapfi
  cho các ca live. Hai chế độ KataGomo được kiểm tra bằng engine mô phỏng.
