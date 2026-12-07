#include <stdlib.h>
#include <string.h>
#include "pf.h"
#include "util.h"

static const char *const g_names[STS_NUM_CHARACTERS] = {
    "Reimu", "Marisa", "Sakuya", "Alice", "Patchouli", "Youmu", "Remilia",
    "Yuyuko", "Yukari", "Suika", "Reisen", "Aya", "Komachi", "Iku", "Tenshi",
    "Sanae", "Cirno", "Meiling", "Utsuho", "Suwako"
};

const char *sts_character_name(int index)
{
    if (index < 0 || index >= STS_NUM_CHARACTERS)
        return "?";
    return g_names[index];
}

sts_pf_status sts_pf_parse(const uint8_t *data, size_t len, sts_profile *out, size_t *consumed)
{
    size_t pos = STS_PF_HEADER_SIZE;

    if (len < STS_PF_HEADER_SIZE)
        return STS_PF_TRUNCATED;
    memcpy(out->header, data, STS_PF_HEADER_SIZE);

    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        for (int slot = 0; slot < STS_NUM_SLOTS; slot++) {
            sts_deck *deck = &out->decks[character][slot];
            if (pos >= len)
                return STS_PF_TRUNCATED;
            int count = data[pos++];
            if (len - pos < (size_t)count * 2)
                return STS_PF_TRUNCATED;
            deck->count = count;
            for (int wau = 0; wau < count; wau++) {
                deck->ids[wau] = (uint16_t)(data[pos] | (data[pos + 1] << 8));
                pos += 2;
            }
        }
    }
    if (consumed)
        *consumed = pos;
    return STS_PF_OK;
}

size_t sts_pf_size(const sts_profile *profile)
{
    size_t count = STS_PF_HEADER_SIZE;
    for (int character = 0; character < STS_NUM_CHARACTERS; character++)
        for (int slot = 0; slot < STS_NUM_SLOTS; slot++)
            count += 1 + (size_t)profile->decks[character][slot].count * 2;
    return count;
}

size_t sts_pf_serialize(const sts_profile *profile, uint8_t *buf, size_t cap)
{
    size_t pos = STS_PF_HEADER_SIZE;

    if (cap < sts_pf_size(profile))
        return 0;
    memcpy(buf, profile->header, STS_PF_HEADER_SIZE);

    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        for (int slot = 0; slot < STS_NUM_SLOTS; slot++) {
            sts_deck tmp = profile->decks[character][slot];
            sts_deck_sort(&tmp);
            buf[pos++] = (uint8_t)tmp.count;
            for (int wau = 0; wau < tmp.count; wau++) {
                buf[pos++] = (uint8_t)(tmp.ids[wau] & 0xFF);
                buf[pos++] = (uint8_t)(tmp.ids[wau] >> 8);
            }
        }
    }
    return pos;
}

sts_pf_status sts_pf_load(const char *path, sts_profile *out, size_t *consumed)
{
    size_t size;
    char *buf = sts_read_file(path, &size);

    if (!buf)
        return STS_PF_IO;
    sts_pf_status status = sts_pf_parse((const uint8_t *)buf, size, out, consumed);
    free(buf);
    return status;
}
