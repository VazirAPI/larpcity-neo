#include "check.h"
#include "larp/hle/modules/files.h"
using namespace larp;
TEST(virtual_drive_parent_stays_at_mount_root) {
  hle::files::mount_at('Q', L"C:\\larp-test\\storage");
  CHECK(hle::files::translate(L"Q:\\..\\outside.txt") == L"C:\\larp-test\\storage\\outside.txt");
  CHECK(hle::files::translate(L"Q:\\dir\\..\\..\\outside.txt") == L"C:\\larp-test\\storage\\outside.txt");
  CHECK(hle::files::translate(L"\\\\?\\Q:\\dir\\..\\..\\outside.txt") == L"\\\\?\\C:\\larp-test\\storage\\outside.txt");
}
TEST(virtual_drive_on_host_root_keeps_absolute_root) {
  hle::files::mount_at('Q', L"C:\\");
  CHECK(hle::files::translate(L"\\\\?\\Q:\\") == L"\\\\?\\C:\\");
}
