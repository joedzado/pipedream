#include <revet/csrf.hpp>
#include <revet/web.hpp>

#include "page_etag.hpp"
#include "store.hpp"

void site_init() {
    pipedream::store::init_db();
    web::use(web::csrf::middleware);
    web::use(page_etag::middleware);
}
