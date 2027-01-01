#include "../third_party/libjuice/include/juice/juice.h"
#include <cstdio>
#include <unistd.h>
int main() { juice_server_credentials_t cr{"u","p",50}; juice_server_config_t sc{}; sc.credentials=&cr; sc.credentials_count=1; sc.max_allocations=50; sc.max_peers=50; sc.bind_address="198.18.1.1"; sc.external_address="198.18.1.1"; sc.port=3479; sc.realm="x"; sc.relay_port_range_begin=50000; sc.relay_port_range_end=50100; printf("%d\n", juice_server_create(&sc)!=nullptr); fflush(stdout); sleep(1500); }
