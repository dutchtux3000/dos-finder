#ifndef FINDER_NET_DXE_HOST_H
#define FINDER_NET_DXE_HOST_H

/* Network modules are always resolved beside Finder's executable. */
int net_dxe_open(const char *name, void *network, void **out);
void net_dxe_log_api_error(const char *name);

#endif
