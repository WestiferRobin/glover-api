#include "test_support.hpp"
#include <sessions/http.hpp>

void test::httpSession(Runner& runner) {
    for (const std::string value :
         {"application/json", " Application/JSON\t", "application/json;charset=utf-8",
          "application/json; charset=\"UTF-8\"", "APPLICATION/JSON ; CHARSET = utf-8"}) {
        runner.run("GloveJson_ContentTypeAccepted_" + show(value),
                   [=] { equal(sessions::detail::isJsonContentType(value), true); });
    }
    for (const std::string value :
         {"", "text/plain", "application/jsonp", "application/json;",
          "application/json; charset=ascii", "application/json; other=utf-8",
          "application/json; charset=utf-8; charset=utf-8", "application/json\r\n",
          "application/json; charset"}) {
        runner.run("GloveJson_ContentTypeRejected_" + show(value),
                   [=] { equal(sessions::detail::isJsonContentType(value), false); });
    }
    runner.run("GloveJson_NoRoleFilter",
               [] { equal(sessions::detail::roleFilter("/gloves").has_value(), false); });
    for (auto role : {::glove::GloveRole::Primary, ::glove::GloveRole::Secondary}) {
        runner.run("GloveJson_ValidRoleFilter_" + show(role), [=] {
            const auto parsed = sessions::detail::roleFilter(
                role == ::glove::GloveRole::Primary ? "/gloves?role=primary" : "/gloves?role=secondary");
            check(parsed.has_value(), "role filter exists");
            equal(*parsed, role);
        });
    }
    runner.run("GloveJson_PercentEncodedRoleFilter", [] {
        const auto parsed = sessions::detail::roleFilter("/gloves?%72ole=pr%69mary");
        check(parsed.has_value(), "decoded role exists");
        equal(*parsed, ::glove::GloveRole::Primary);
    });
    for (const std::string query : {"", "role", "role=", "role=left", "role=Primary", "hand=left",
                                    "role=primary&role=secondary", "role=primary&",
                                    "role=primary&x=1", "role=primary=", "role=pri+mary",
                                    "%ro=primary", "role=%", "role=%GG", "role=primary%00"}) {
        runner.run("GloveJson_InvalidRoleFilter_" + show(query), [=] {
            throws<std::invalid_argument>(
                [&] { (void)sessions::detail::roleFilter("/gloves?" + query); });
        });
    }
}
