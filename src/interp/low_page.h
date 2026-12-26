#ifndef S32_LOW_PAGE_H
#define S32_LOW_PAGE_H

/* Makes the access a host context stopped at in the closed first page: any load from the program's code, and in host
   functions also accesses to page zero, which are as harmless there as in an open page. 0 when it cannot. */
int low_page_access(void *context, int host);

#endif
