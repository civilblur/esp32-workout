#include "ui_kit/model/boot_heading.h"

#include "copy/copy.h"

namespace ui_kit {

std::string make_boot_heading(std::string_view version) {
  std::string heading(copy::get_copy(copy::CopyId::boot_heading, copy::Language::en));
  heading += " V";
  heading += version;
  return heading;
}

}  // namespace ui_kit
