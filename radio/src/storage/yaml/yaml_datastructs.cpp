/*
 * Copyright (C) EdgeTX
 *
 * Based on code named
 *   opentx - https://github.com/opentx/opentx
 *   th9x - http://code.google.com/p/th9x
 *   er9x - http://code.google.com/p/er9x
 *   gruvin9x - http://code.google.com/p/gruvin9x
 *
 * License GPLv2: http://www.gnu.org/licenses/gpl-2.0.html
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include "edgetx.h"
#include "yaml_node.h"

// Warning: this file must be kept in sync with the CMakeLists.txt
//          in the same directory.

#include "yaml_inputs.inc"
#include "yaml_datastructs_funcs.cpp"

#if defined(PCBX10) || defined(PCBX12S)
 #if defined(RADIO_T15)
  #include "yaml_datastructs_t15.cpp"
 #elif defined(RADIO_F16)
  #include "yaml_datastructs_f16.cpp"
 #else
  #include "yaml_datastructs_x10.cpp"
 #endif
#elif defined(PCBGX10)
 #include "yaml_datastructs_gx10.cpp"
#elif defined(PCBTX15)
 #include "yaml_datastructs_tx15.cpp"
#elif defined(PCBGX15)
 #include "yaml_datastructs_gx15.cpp"
#elif defined(PCBT15)
 #include "yaml_datastructs_t15pro.cpp"
#elif defined(PCBT15H7)
 #include "yaml_datastructs_t15h7.cpp"
#elif defined(PCBT18H7)
 #include "yaml_datastructs_t18h7.cpp"
#elif defined(PCBTX16SMK3)
 #include "yaml_datastructs_tx16smk3.cpp"
#elif defined(PCBV12)
 #include "yaml_datastructs_v12.cpp"
#elif defined(PCBH17)
 #include "yaml_datastructs_h17.cpp"
#elif defined(PCBH750DEV)
 #include "yaml_datastructs_h750dev.cpp"
#elif defined(RADIO_T22)
  #include "yaml_datastructs_t22.cpp"
#elif defined(PCBV15)
 #include "yaml_datastructs_v15.cpp"
#elif defined(PCBPL18)
 #if defined(RADIO_NB4P)
  #include "yaml_datastructs_nb4p.cpp"
 #elif defined(RADIO_NV14_FAMILY)  
  #include "yaml_datastructs_nv14.cpp"
 #elif defined(RADIO_PL18U)  
  #include "yaml_datastructs_pl18u.cpp"
 #else
  #include "yaml_datastructs_pl18.cpp"
 #endif
#elif defined(PCBST16)
 #include "yaml_datastructs_st16.cpp"
#elif defined(PCBC14)
 #include "yaml_datastructs_c14.cpp"
#elif defined(PCBPA01)
 #include "yaml_datastructs_pa01.cpp"
#elif defined(RADIO_AT32F435)
 #include "yaml_datastructs_t20.cpp"
#elif defined(PCBX7)
 #if defined(RADIO_TPRO) || defined(RADIO_TPROV2) || defined(RADIO_BUMBLEBEE)
  #include "yaml_datastructs_tpro.cpp"
 #elif defined(RADIO_FAMILY_T20)
  #include "yaml_datastructs_t20.cpp"
 #elif defined(RADIO_GX12)
   #include "yaml_datastructs_gx12.cpp"
 #elif defined(RADIO_COMMANDO8) || defined(RADIO_LR3PRO) || defined(RADIO_T8) || defined(RADIO_T12) || defined(RADIO_TLITE)
  #include "yaml_datastructs_xlite.cpp"
 #else
  #include "yaml_datastructs_128x64.cpp"
 #endif
#elif defined(PCBN14)
  #include "yaml_datastructs_n14.cpp"
#elif defined(PCBX9LITE)
 #include "yaml_datastructs_128x64.cpp"
#elif defined(PCBXLITE) && !defined(PCBXLITES)
 #include "yaml_datastructs_xlite.cpp"
#elif defined(PCBXLITES)
 #include "yaml_datastructs_xlites.cpp"
#elif defined(PCBX9E)
 #include "yaml_datastructs_x9e.cpp"
#elif defined(PCBX9D) || defined(PCBX9DP)
 #if PCBREV < 2019
  #include "yaml_datastructs_x9d.cpp"
 #else
  #include "yaml_datastructs_x9dp2019.cpp"
 #endif
#else
#error "Board not supported by YAML storage"
#endif

#if defined(COLORLCD)
// Root node describing only the main-view configuration. It reuses the
// sub-node tables emitted by the code generator above, so nothing needs to be
// regenerated. The screen/topbar nodes carry a bit size of 0 and their
// read/write callbacks address g_model directly, so only topbarWidgetWidth and
// view are read from / written to the buffer passed to the tree walker.
static const struct YamlNode struct_ScreensData[] = {
  YAML_ARRAY("screenData", 0, MAX_CUSTOM_SCREENS, struct_CustomScreenData, screen_is_active),
  YAML_STRUCT("topbarData", 0, struct_TopBarPersistentData, isAlwaysActive),
  YAML_ARRAY("topbarWidgetWidth", 8, MAX_TOPBAR_ZONES, struct_unsigned_8, NULL),
  YAML_UNSIGNED( "view", 8 ),
  YAML_END
};

static const struct YamlNode __ScreensData_root_node = YAML_ROOT( struct_ScreensData );

const YamlNode* get_screensdata_nodes()
{
  return &__ScreensData_root_node;
}
#endif
