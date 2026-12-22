// Same enum and same template instantiations in two translation units: must link and agree.
#include "check.hpp"
#include <string>

std::string RunA();
std::string RunB();

int main()
{
	CHECK(RunA().find("x: 1 (100.0%)") != std::string::npos);
	CHECK(RunB().find("y: 2 (100.0%)") != std::string::npos);
	return check::finish("multi_tu");
}
