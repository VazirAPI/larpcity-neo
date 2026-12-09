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

TEST(virtual_drive_unc_mount_clamps_repeated_parent_components) {
  // Synthetic UNC spellings only: translation does not contact a server.
  const std::wstring root = L"\\\\larp-test-server\\share\\storage";
  hle::files::mount_at('Q', root);
  CHECK(hle::files::translate(L"Q:\\..\\..\\outside.txt") == root + L"\\outside.txt");
  CHECK(hle::files::translate(L"Q:/dir/../../../../outside.txt") == root + L"\\outside.txt");
  CHECK(hle::files::translate(L"\\\\?\\Q:\\dir\\..\\..\\..\\outside.txt") ==
        L"\\\\?\\UNC\\larp-test-server\\share\\storage\\outside.txt");

  const std::wstring extended = L"\\\\?\\UNC\\larp-test-server\\share\\storage";
  hle::files::mount_at('Q', extended);
  CHECK(hle::files::translate(L"Q:\\..\\..\\outside.txt") == extended + L"\\outside.txt");
  CHECK(hle::files::translate(L"\\\\?\\Q:\\dir\\..\\..\\..\\outside.txt") ==
        extended + L"\\outside.txt");
}
