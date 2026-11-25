#ifndef BILI_SDK_API_INTERACT_H
#define BILI_SDK_API_INTERACT_H

#include <stdint.h>

int bs_triple(int64_t aid);
int bs_fav_add(int64_t aid, int64_t folder_id);
int bs_comment_replies(int64_t oid, int64_t root, char **out_json);

#endif /* BILI_SDK_API_INTERACT_H */
