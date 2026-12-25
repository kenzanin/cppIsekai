#include "core/img.hpp"
#include <SimpleIni.h>
#include "api_ctx.hpp"





namespace http::api {

void register_admin_plugins(Ctx& c);
void register_admin_config(Ctx& c);
void register_admin_system(Ctx& c);

void register_admin(Ctx& c) {
    register_admin_plugins(c);
    register_admin_config(c);
    register_admin_system(c);
}

} // namespace http::api
