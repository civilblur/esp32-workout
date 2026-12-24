#include "journal/adapter/littlefs_journal_files.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

#include "esp_littlefs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "journal/adapter/journal_partition.h"

namespace journal {
namespace {

std::string to_path(std::string_view name) { return std::string(kJournalBasePath) + "/" + std::string(name); }

std::unexpected<shared::Error> make_failure() { return std::unexpected(shared::Error::storage_failed); }

std::unexpected<shared::Error> make_errno_failure() {
  return std::unexpected(errno == ENOENT ? shared::Error::not_found : shared::Error::storage_failed);
}

// Writes the bytes and syncs them; ok only when every step was. LittleFS commits a file's new content at the sync.
shared::Result<void> write_and_sync(const std::string& path, const char* mode, std::string_view bytes) {
  std::FILE* file = std::fopen(path.c_str(), mode);
  if (file == nullptr) return make_failure();
  bool is_written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  is_written = is_written && std::fflush(file) == 0;
  is_written = is_written && fsync(fileno(file)) == 0;
  const bool is_closed = std::fclose(file) == 0;
  if (!is_written || !is_closed) return make_failure();
  return {};
}

struct Usage {
  size_t total_bytes = 0;
  size_t used_bytes = 0;
};

shared::Result<Usage> read_usage() {
  Usage usage;
  if (esp_littlefs_info(kJournalPartitionLabel, &usage.total_bytes, &usage.used_bytes) != ESP_OK) {
    return make_failure();
  }
  return usage;
}

}  // namespace

shared::Result<std::vector<std::string>> LittlefsJournalFiles::list_files() const {
  DIR* folder = opendir(kJournalBasePath);
  if (folder == nullptr) return make_failure();
  std::vector<std::string> names;
  errno = 0;  // readdir returns null both at the end and on an error
  while (const dirent* entry = readdir(folder)) {
    if (entry->d_type != DT_DIR) names.emplace_back(entry->d_name);
  }
  const bool is_complete = errno == 0;
  if (closedir(folder) != 0 || !is_complete) return make_failure();
  return names;
}

// Yields first. The open reads every month file on app_main (core 0), and flash reads and parsing never block: a long
// journal would keep core 0's idle task off past the task watchdog's 15 s, which panics. Here the yield holds whoever
// reads the records, and no more than one month is read and parsed between two.
shared::Result<std::string> LittlefsJournalFiles::read_file(std::string_view name) const {
  vTaskDelay(1);
  std::FILE* file = std::fopen(to_path(name).c_str(), "rb");
  if (file == nullptr) return make_errno_failure();
  std::string text;
  struct stat info{};
  if (fstat(fileno(file), &info) == 0) text.reserve(static_cast<size_t>(info.st_size));
  char piece[512];
  size_t read_bytes = 0;
  while ((read_bytes = std::fread(piece, 1, sizeof piece, file)) > 0) text.append(piece, read_bytes);
  const bool is_failed = std::ferror(file) != 0;
  if (std::fclose(file) != 0 || is_failed) return make_failure();
  return text;
}

shared::Result<void> LittlefsJournalFiles::append_and_sync(std::string_view name, std::string_view bytes) {
  return write_and_sync(to_path(name), "ab", bytes);
}

// Not truncate(): esp_littlefs's does not report a failed close, which is where it commits the cut.
shared::Result<void> LittlefsJournalFiles::truncate_file(std::string_view name, size_t size) {
  const int file = open(to_path(name).c_str(), O_RDWR);
  if (file < 0) return make_errno_failure();
  struct stat info{};
  bool is_cut = fstat(file, &info) == 0;
  if (is_cut && static_cast<size_t>(info.st_size) > size) {
    is_cut = ftruncate(file, static_cast<off_t>(size)) == 0 && fsync(file) == 0;
  }
  const bool is_closed = close(file) == 0;
  if (!is_cut || !is_closed) return make_failure();
  return {};
}

shared::Result<void> LittlefsJournalFiles::replace_file(std::string_view name, std::string_view bytes) {
  const std::string path = to_path(name);
  const std::string temporary = path + ".tmp";
  if (auto written = write_and_sync(temporary, "wb", bytes); !written) return written;
  if (std::rename(temporary.c_str(), path.c_str()) != 0) return make_failure();  // atomic on LittleFS
  return {};
}

shared::Result<int64_t> LittlefsJournalFiles::get_free_bytes() const {
  const auto usage = read_usage();
  if (!usage) return std::unexpected(usage.error());
  if (usage->used_bytes >= usage->total_bytes) return 0;
  return static_cast<int64_t>(usage->total_bytes - usage->used_bytes);
}

shared::Result<int64_t> LittlefsJournalFiles::get_total_bytes() const {
  const auto usage = read_usage();
  if (!usage) return std::unexpected(usage.error());
  return static_cast<int64_t>(usage->total_bytes);
}

}  // namespace journal
