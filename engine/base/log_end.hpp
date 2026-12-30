// The last words of a program that ends by a mistake: what was said until then is written, and what ended it. The inside of the log.
#pragma once

namespace engine::logging {

void catch_the_end();  // from here on signals such as SIGSEGV, and exceptions that nobody catches, come here first
void leave_the_end_alone();  // and from here on they go again to whoever was there before

}  // namespace engine::logging
