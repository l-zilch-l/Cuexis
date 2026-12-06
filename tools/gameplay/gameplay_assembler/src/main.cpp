#include <cuexis/tools/gameplay_assembler_cli.hpp>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view{argv[1]} == "--help") {
        std::cout << "Usage: cuexis_gameplay_assemble --base CXC --foundation PACKED --source FILE "
                     "--source-kind inline|cxt --entry-id ID --configuration FILE --output PATH "
                     "--publish cxc|filesystem --configuration-budget LIMITS --graph-budget LIMITS "
                     "--test-only true [--binding ID --module ID --export ID [--parameter ID=N]]\n";
        return 0;
    }
    return cuexis::tools::runGameplayAssembler(argc, argv);
}
