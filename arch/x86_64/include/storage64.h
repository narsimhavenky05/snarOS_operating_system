#ifndef STORAGE64_H
#define STORAGE64_H
#include <stdint.h>
#include <stddef.h>
#define BLOCK64_SECTOR 512u
#define VFS64_FILE_LIMIT (64u*1024u)
#define VFS64_PATH_LIMIT 120u
#define FAT64_DIR_LIMIT 128u
struct pci64_addr {uint8_t bus,device,function;};
struct pci64_device {struct pci64_addr addr;uint16_t vendor,device;uint8_t class_code,subclass,prog_if,header;};
struct pci64_cap {uint64_t physical;uint32_t length,notify_multiplier;};
typedef uint32_t (*pci64_read_fn)(void *,struct pci64_addr,unsigned);
typedef int (*pci64_visit_fn)(void *,const struct pci64_device *);
uint32_t pci64_config_read(void *,struct pci64_addr,unsigned);
int pci64_scan(pci64_read_fn,void *,pci64_visit_fn,void *,unsigned *);
int pci64_virtio_caps(pci64_read_fn,void *,struct pci64_addr,struct pci64_cap caps[5]);
int pci64_enable_memory_master(struct pci64_addr,int enable);
typedef int (*block64_read_fn)(void *,uint64_t,void *);
typedef int (*block64_write_fn)(void *,uint64_t,const void *);
typedef int (*block64_flush_fn)(void *);
struct block64 {uint64_t sectors;block64_read_fn read;void *context;block64_write_fn write;block64_flush_fn flush;};
int block64_write(const struct block64 *,uint64_t,unsigned,const void *);
int block64_flush(const struct block64 *);
struct partition64 {uint64_t first,count;unsigned kind;};
/* 1 supported partition, 0 no partition table, -1 invalid/unsupported table */
int partition64_find(const struct block64 *,struct partition64 *);
int block64_read(const struct block64 *,uint64_t lba,unsigned count,void *);
int virtio64_init(const struct pci64_device *,struct block64 *);
struct fat64 {const struct block64 *disk;uint64_t first,total,fat,data;uint32_t clusters,fat_sectors,root,spc;unsigned writable;};
struct vfs64_node {char name[27];uint32_t cluster,size;uint8_t directory;};
typedef int (*vfs64_visit_fn)(void *,const struct vfs64_node *);
int fat64_mount(struct fat64 *,const struct block64 *,uint64_t first,uint64_t count);
int fat64_lookup(const struct fat64 *,const char *,struct vfs64_node *);
int fat64_list(const struct fat64 *,const struct vfs64_node *,vfs64_visit_fn,void *);
/* Exact byte range. Failure may leave a partial destination after an I/O error. */
int fat64_read_range(const struct fat64 *,const struct vfs64_node *,size_t offset,void *,size_t bytes);
int fat64_read_file(const struct fat64 *,const struct vfs64_node *,void *,size_t);
int fat64_write_file(struct fat64 *,const char *,const void *,size_t);
int fat64_create(struct fat64 *,const char *,const void *,size_t);
int vfs64_create(const char *,const void *,size_t);
int fat64_mkdir(struct fat64 *,const char *);
int fat64_remove(struct fat64 *,const char *,int directory);
int vfs64_resolve(const char *,const char *,char out[VFS64_PATH_LIMIT+1]);
int vfs64_writable(void);
unsigned vfs64_partition(void);
int vfs64_write(const char *,const void *,size_t);
int vfs64_mkdir(const char *);
int vfs64_remove(const char *,int);
int vfs64_mount(const struct block64 *);
int vfs64_lookup(const char *,struct vfs64_node *);
int vfs64_list(const char *,vfs64_visit_fn,void *);
int vfs64_read_range(const struct vfs64_node *,size_t offset,void *,size_t bytes);
int vfs64_read(const struct vfs64_node *,void *,size_t);
void block64_cache_start(const struct block64 *);
uint64_t block64_hits(void);
uint64_t block64_misses(void);
void storage64_copy(char *,int);
int storage64_boot(void);
int storage64_sync(void);
void storage64_tree(const char *);
struct storage64_counts {uint32_t lines,words,bytes;};
int storage64_measure(const char *,struct storage64_counts *);
void storage64_wc(const char *);
int storage64_crc32(const char *,uint32_t *);
void storage64_checksum(const char *);
void storage64_info(void);
void storage64_ls(const char *);
void storage64_lines(const char *,int);
void storage64_grep(const char *);
void storage64_cmp(const char *);
void storage64_hex(const char *);
void storage64_strings(const char *);
void storage64_find(const char *);
void storage64_cat(const char *);
void storage64_stat(const char *);
int storage64_run(const char *);
void storage64_cd(const char *);
void storage64_pwd(void);
void storage64_mutate(const char *,char *);

#endif
