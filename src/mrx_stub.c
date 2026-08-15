extern void* root_directory(int);
extern long current_dir_size(void);
void __attribute__((unused)) root_directory_stub(int) {}
long __attribute__((unused)) current_dir_size_stub(void) { return 0; }
