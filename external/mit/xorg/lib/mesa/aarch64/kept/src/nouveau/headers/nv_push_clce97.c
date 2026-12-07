#include "nv_push_clce97.h"

#include <stdio.h>

#include "util/u_math.h"





const char *P_PARSE_NVCD97_MTHD(uint16_t idx) ATTRIBUTE_COLD;
void P_DUMP_NVCD97_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                                   const char *prefix) ATTRIBUTE_COLD;

const char*
P_PARSE_NVCE97_MTHD(uint16_t idx)
{
    switch (idx) {

  
    default:

    return P_PARSE_NVCD97_MTHD(idx);

                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    case NVCE97_SET_COLOR_ZERO_BANDWIDTH_CLEAR:
        return "NVCE97_SET_COLOR_ZERO_BANDWIDTH_CLEAR";
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        case NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG:
        return "NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG";
    case NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG:
        return "NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG";
    case NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG:
        return "NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG";
                                                                                                                                                                                                                                                                                                                                                                                                                    case NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG_NO_WFI:
        return "NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG_NO_WFI";
    case NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG_NO_WFI:
        return "NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG_NO_WFI";
    case NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG_NO_WFI:
        return "NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG_NO_WFI";
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        
    }
}

void
P_DUMP_NVCE97_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                         const char *prefix)
{
    UNUSED uint32_t parsed;
    switch (idx) {

  
    default:

    P_DUMP_NVCD97_MTHD_DATA(fp, idx, data, prefix);
    break;

                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  
    case NVCE97_SET_COLOR_ZERO_BANDWIDTH_CLEAR:

    
        parsed = (data >> 0) & ((1u << 30) - 1);
        fprintf(fp, "%s.SLOT_DISABLE_MASK = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      
    case NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                                                                                                                                                                                                                                                                                  
    case NVCE97_INVALIDATE_SAMPLER_CACHE_BY_TAG_NO_WFI:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVCE97_INVALIDATE_TEXTURE_HEADER_CACHE_BY_TAG_NO_WFI:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVCE97_INVALIDATE_TEXTURE_DATA_CACHE_BY_TAG_NO_WFI:

    
        parsed = data;
        fprintf(fp, "%s.TAG = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            }
}
