#include <doctest/doctest.h>
#include <mu/version.h>

TEST_CASE("numeric_compare") { CHECK(mu::IsUpdateAvailable("0.1.7","0.1.10")); CHECK_FALSE(mu::IsUpdateAvailable("0.1.10","0.1.7")); }
TEST_CASE("prefix_only_difference_is_equal") { CHECK(mu::CompareVersions("EA_0.1.7","0.1.7")==0); CHECK(mu::CompareVersions("v0.1.7","V0.1.7")==0); CHECK_FALSE(mu::IsUpdateAvailable("0.1.7","EA_0.1.7")); }
TEST_CASE("missing_parts_are_zero") { CHECK(mu::CompareVersions("1.2","1.2.0")==0); CHECK(mu::IsUpdateAvailable("1.2","1.2.1")); }
TEST_CASE("unparseable_differs_means_update") { CHECK(mu::IsUpdateAvailable("beta","gamma")); CHECK_FALSE(mu::IsUpdateAvailable("beta","beta")); }
TEST_CASE("empty_installed_is_update") { CHECK(mu::IsUpdateAvailable("","1.0")); }
