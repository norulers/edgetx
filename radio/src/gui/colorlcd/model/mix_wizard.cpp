/*
 * Copyright (C) EdgeTX
 *
 * License GPLv2: http://www.gnu.org/licenses/gpl-2.0.html
 */

#include "mix_wizard.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "button.h"
#include "choice.h"
#include "curve_param.h"
#include "curves.h"
#include "dialog.h"
#include "etx_lv_theme.h"
#include "getset_helpers.h"
#include "hal/adc_driver.h"
#include "hal/switch_driver.h"
#include "input_mapping.h"
#include "mixes.h"
#include "modal_window.h"
#include "pagegroup.h"
#include "source_numberedit.h"
#include "sourcechoice.h"
#include "static.h"
#include "strhelpers.h"
#include "switches.h"
#include "switchchoice.h"
#include "textedit.h"
#include "timer_setup.h"
#include "toggleswitch.h"

#define SET_DIRTY() storageDirty(EE_MODEL)

static uint8_t findMixInsertIndex(uint8_t channel)
{
  uint8_t idx = 0;
  while (idx < MAX_MIXERS) {
    MixData* mix = mixAddress(idx);
    if (is_memclear(mix, sizeof(MixData))) break;
    if (mix->destCh > channel) break;
    idx++;
  }
  return idx;
}

static mixsrc_t defaultSourceForChannel(uint8_t channel)
{
  mixsrc_t src = channel + 1;
  if (!isSourceAvailable(src)) {
    if (channel >= adcGetMaxInputs(ADC_INPUT_MAIN)) {
      src = MIXSRC_FIRST_STICK + channel;
    } else {
      src = MIXSRC_FIRST_STICK + inputMappingChannelOrder(channel);
    }
    while (!isSourceAvailable(src)) src++;
  }
  return src;
}

MixWizard::MixWizard(int16_t _channel, int16_t _editIndex) :
    Page(ICON_MODEL_MIXER, PAD_ZERO),
    editIndex(_editIndex)
{
  setDarkHeader(ICON_MODEL_MIXER);
  header->setTitle(STR_MIX_WIZARD);

  lv_obj_set_style_bg_color(body->getLvObj(), lv_color_make(0x18, 0x18, 0x18),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(body->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_grad_dir(body->getLvObj(), LV_GRAD_DIR_NONE, LV_PART_MAIN);
  lv_obj_set_style_text_color(body->getLvObj(), lv_color_white(), LV_PART_MAIN);
  body->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_SMALL, LCD_W,
                      LCD_H - EdgeTxStyles::MENU_HEADER_HEIGHT);
  body->padAll(PAD_SMALL);

  if (editIndex >= 0 && editIndex < MAX_MIXERS) {
    tempMix = *mixAddress(editIndex);
    channel = tempMix.destCh;
  } else {
    editIndex = -1;
    memclear(&tempMix, sizeof(tempMix));
    channel = (_channel >= 0 && _channel < MAX_OUTPUT_CHANNELS)
                  ? static_cast<uint8_t>(_channel)
                  : 0;
    tempMix.destCh = channel;
    tempMix.srcRaw = defaultSourceForChannel(channel);
    tempMix.weight = 100;
    tempMix.mltpx = MLTPX_ADD;
  }

  content = new Window(body, rect_t{0, 0, LV_PCT(100), 0});
  content->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_SMALL);
  lv_obj_set_width(content->getLvObj(), lv_pct(100));
  lv_obj_set_flex_grow(content->getLvObj(), 1);
  lv_obj_set_scroll_dir(content->getLvObj(), LV_DIR_VER);
  lv_obj_set_scrollbar_mode(content->getLvObj(), LV_SCROLLBAR_MODE_AUTO);

  navBar = new Window(body, rect_t{0, 0, LV_PCT(100), 0});
  navBar->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
  lv_obj_set_width(navBar->getLvObj(), lv_pct(100));

  backBtn = new TextButton(navBar, rect_t{}, STR_WIZARD_BACK, [=]() {
    prevStep();
    return 0;
  });
  lv_obj_set_flex_grow(backBtn->getLvObj(), 1);
  lv_obj_set_height(backBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
  applyDarkBtnStyle(backBtn->getLvObj());

  nextBtn = new TextButton(navBar, rect_t{}, STR_WIZARD_NEXT, [=]() {
    nextStep();
    return 0;
  });
  lv_obj_set_flex_grow(nextBtn->getLvObj(), 1);
  lv_obj_set_height(nextBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
  applyDarkBtnStyle(nextBtn->getLvObj());

  buildStep();
}

void MixWizard::onCancel()
{
  closeWindow();
}

Window* MixWizard::addRow(const char* label)
{
  auto row = new Window(content, rect_t{});
  row->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
  lv_obj_set_width(row->getLvObj(), lv_pct(100));
  lv_obj_set_height(row->getLvObj(), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(row->getLvObj(), lv_color_make(0x28, 0x28, 0x28),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(row->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(row->getLvObj(), 0, LV_PART_MAIN);
  lv_obj_set_style_radius(row->getLvObj(), 4, LV_PART_MAIN);
  row->padAll(PAD_SMALL);
  lv_obj_set_style_pad_row(row->getLvObj(), PAD_SMALL, LV_PART_MAIN);
  lv_obj_set_style_pad_column(row->getLvObj(), PAD_SMALL, LV_PART_MAIN);
  lv_obj_set_flex_align(row->getLvObj(), LV_FLEX_ALIGN_START,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  if (label) {
    auto lbl = new StaticText(row, rect_t{}, label, COLOR_WHITE_INDEX);
    lv_obj_set_width(lbl->getLvObj(), lv_pct(36));
    lv_obj_set_style_text_color(lbl->getLvObj(), lv_color_white(), LV_PART_MAIN);
  }
  return row;
}

void MixWizard::buildStep()
{
  content->clear();

  const char* stepTitle = STR_MENU_CHANNELS;
  switch (currentStep) {
    case 0:
      stepTitle = STR_MENU_CHANNELS;
      buildChannelStep();
      break;
    case 1:
      stepTitle = STR_SOURCE;
      buildSourceStep();
      break;
    case 2:
      stepTitle = STR_WEIGHT;
      buildWeightStep();
      break;
    case 3:
      stepTitle = STR_SWITCH;
      buildSwitchStep();
      break;
    default:
      stepTitle = STR_MIX_SUMMARY;
      buildSummaryStep();
      break;
  }

  char title[48];
  snprintf(title, sizeof(title), "%d/%d  %s", currentStep + 1, STEP_COUNT,
           stepTitle);
  header->setTitle2(title);

  if (backBtn) backBtn->show(currentStep > 0);
  if (nextBtn)
    nextBtn->setText(currentStep == STEP_COUNT - 1 ? STR_WIZARD_APPLY
                                                   : STR_WIZARD_NEXT);
}

void MixWizard::buildChannelStep()
{
  if (editIndex >= 0) {
    auto row = addRow(STR_MENU_CHANNELS);
    std::string chName(getSourceString(MIXSRC_FIRST_CH + tempMix.destCh));
    auto value = new StaticText(row, rect_t{}, chName.c_str(),
                                COLOR_WHITE_INDEX);
    lv_obj_set_flex_grow(value->getLvObj(), 1);
    lv_obj_set_style_text_color(value->getLvObj(),
                                lv_color_make(0xFF, 0x8C, 0x00), LV_PART_MAIN);
    lv_group_focus_obj(nextBtn->getLvObj());
    return;
  }

  std::vector<std::string> channelNames;
  for (uint8_t ch = 0; ch < MAX_OUTPUT_CHANNELS; ch++) {
    channelNames.emplace_back(getSourceString(MIXSRC_FIRST_CH + ch));
  }

  auto row = addRow(STR_MENU_CHANNELS);
  auto choice = new Choice(
      row, rect_t{}, channelNames, 0, MAX_OUTPUT_CHANNELS - 1,
      [=]() { return static_cast<int>(tempMix.destCh); },
      [=](int value) {
        tempMix.destCh = static_cast<uint8_t>(value);
        channel = tempMix.destCh;
        tempMix.srcRaw = defaultSourceForChannel(channel);
      });
  lv_obj_set_flex_grow(choice->getLvObj(), 1);
  applyDarkBtnStyle(choice->getLvObj());
  lv_group_focus_obj(choice->getLvObj());
}

void MixWizard::buildSourceStep()
{
  auto row = addRow(STR_MIXNAME);
  auto nameEdit = new ModelTextEdit(row, rect_t{}, tempMix.name,
                                    sizeof(tempMix.name));
  lv_obj_set_flex_grow(nameEdit->getLvObj(), 1);
  applyDarkBtnStyle(nameEdit->getLvObj());

  row = addRow(STR_SOURCE);
  auto srcChoice = new SourceChoice(
      row, rect_t{}, 0, MIXSRC_LAST,
      [=]() -> int16_t { return static_cast<int16_t>(tempMix.srcRaw); },
      [=](int16_t value) { tempMix.srcRaw = value; }, true);
  lv_obj_set_flex_grow(srcChoice->getLvObj(), 1);
  applyDarkBtnStyle(srcChoice->getLvObj());
  lv_group_focus_obj(srcChoice->getLvObj());
}

void MixWizard::buildWeightStep()
{
  auto row = addRow(STR_WEIGHT);
  auto weight = new SourceNumberEdit(
      row, MIX_WEIGHT_MIN, MIX_WEIGHT_MAX,
      [=]() -> int32_t { return static_cast<int32_t>(tempMix.weight); },
      [=](int32_t value) { tempMix.weight = value; }, MIXSRC_FIRST);
  weight->setSuffix("%");
  lv_obj_set_flex_grow(weight->getLvObj(), 1);
  applyDarkBtnStyle(weight->getLvObj());

  row = addRow(STR_OFFSET);
  auto offset = new SourceNumberEdit(
      row, MIX_OFFSET_MIN, MIX_OFFSET_MAX,
      [=]() -> int32_t { return static_cast<int32_t>(tempMix.offset); },
      [=](int32_t value) { tempMix.offset = value; }, MIXSRC_FIRST);
  offset->setSuffix("%");
  lv_obj_set_flex_grow(offset->getLvObj(), 1);
  applyDarkBtnStyle(offset->getLvObj());

  if (hasPriorMixOnChannel()) {
    row = addRow(STR_MULTPX);
    auto mltpx = new Choice(
        row, rect_t{}, STR_VMLTPX, 0, 2,
        [=]() { return static_cast<int>(tempMix.mltpx); },
        [=](int value) { tempMix.mltpx = static_cast<uint8_t>(value); });
    lv_obj_set_flex_grow(mltpx->getLvObj(), 1);
    applyDarkBtnStyle(mltpx->getLvObj());
  }

  lv_group_focus_obj(weight->getLvObj());
}

void MixWizard::buildSwitchStep()
{
  auto row = addRow(STR_SWITCH);
  auto swtch = new SwitchChoice(
      row, rect_t{}, SWSRC_FIRST_IN_MIXES, SWSRC_LAST_IN_MIXES,
      [=]() -> int16_t { return static_cast<int16_t>(tempMix.swtch); },
      [=](int16_t value) { tempMix.swtch = value; });
  lv_obj_set_flex_grow(swtch->getLvObj(), 1);
  applyDarkBtnStyle(swtch->getLvObj());

  row = addRow(STR_CURVE);
  auto curve = new CurveParam(
      row, rect_t{}, &tempMix.curve,
      [=](int32_t value) { tempMix.curve.value = value; }, MIXSRC_FIRST,
      tempMix.srcRaw);
  lv_obj_set_flex_grow(curve->getLvObj(), 1);
  applyDarkBtnStyle(curve->getLvObj());
  lv_group_focus_obj(swtch->getLvObj());
}

std::string MixWizard::summaryText() const
{
  std::string text;
  char line[96];
  char value[32];

  auto add = [&](const char* label, const char* val) {
    snprintf(line, sizeof(line), "%s: %s\n", label, val);
    text += line;
  };

  add(STR_MENU_CHANNELS, getSourceString(MIXSRC_FIRST_CH + tempMix.destCh));

  if (tempMix.name[0]) add(STR_MIXNAME, tempMix.name);
  add(STR_SOURCE, getSourceString(tempMix.srcRaw));

  getValueOrSrcVarString(value, sizeof(value), tempMix.weight, 0, "%");
  add(STR_WEIGHT, value);

  getValueOrSrcVarString(value, sizeof(value), tempMix.offset, 0, "%");
  add(STR_OFFSET, value);

  char swName[16];
  if (tempMix.swtch) {
    getSwitchPositionName(swName, tempMix.swtch);
    add(STR_SWITCH, swName);
  }

  if (tempMix.curve.value) {
    char curveName[24];
    getCurveRefString(curveName, sizeof(curveName), tempMix.curve);
    add(STR_CURVE, curveName);
  }

  if (hasPriorMixOnChannel()) {
    add(STR_MULTPX, STR_VMLTPX[tempMix.mltpx]);
  }

  return text;
}

void MixWizard::buildSummaryStep()
{
  auto card = new Window(content, rect_t{});
  card->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_TINY);
  lv_obj_set_width(card->getLvObj(), lv_pct(100));
  lv_obj_set_style_bg_color(card->getLvObj(), lv_color_make(0x28, 0x28, 0x28),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(card->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(card->getLvObj(), 0, LV_PART_MAIN);
  lv_obj_set_style_radius(card->getLvObj(), 4, LV_PART_MAIN);
  card->padAll(PAD_MEDIUM);

  std::string text = summaryText();
  auto summary = new StaticText(card, rect_t{}, text.c_str(),
                                COLOR_WHITE_INDEX);
  lv_obj_set_width(summary->getLvObj(), lv_pct(100));
  lv_obj_set_style_text_color(summary->getLvObj(), lv_color_white(),
                              LV_PART_MAIN);

  if (editIndex >= 0) {
    auto delBtn = new TextButton(content, rect_t{}, STR_DELETE, [=]() {
      deleteCurrentMix();
      return 0;
    });
    lv_obj_set_width(delBtn->getLvObj(), lv_pct(100));
    lv_obj_set_height(delBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
    applyDarkBtnStyle(delBtn->getLvObj());
    lv_obj_set_style_bg_color(delBtn->getLvObj(),
                              lv_color_make(0x60, 0x18, 0x18), LV_PART_MAIN);
  }

  lv_group_focus_obj(nextBtn->getLvObj());
}

bool MixWizard::hasPriorMixOnChannel() const
{
  if (editIndex >= 0) {
    return editIndex > 0 &&
           mixAddress(editIndex - 1)->destCh == tempMix.destCh;
  }

  for (uint8_t i = 0; i < MAX_MIXERS; i++) {
    MixData* mix = mixAddress(i);
    if (is_memclear(mix, sizeof(MixData))) break;
    if (mix->destCh == tempMix.destCh) return true;
  }
  return false;
}

void MixWizard::nextStep()
{
  if (currentStep < STEP_COUNT - 1) {
    currentStep++;
    buildStep();
  } else {
    apply();
  }
}

void MixWizard::prevStep()
{
  if (currentStep > 0) {
    currentStep--;
    buildStep();
  }
}

void MixWizard::apply()
{
  if (editIndex < 0) {
    if (getMixCount() >= MAX_MIXERS) {
      new MessageDialog(STR_WARNING, STR_NOFREEMIXER);
      return;
    }

    uint8_t ch = tempMix.destCh;
    uint8_t idx = findMixInsertIndex(ch);
    ::insertMix(idx, ch);
    MixData* dst = mixAddress(idx);
    if (tempMix.srcRaw == 0) tempMix.srcRaw = dst->srcRaw;
    *dst = tempMix;
    dst->destCh = ch;
  } else {
    MixData* dst = mixAddress(editIndex);
    uint8_t ch = dst->destCh;
    *dst = tempMix;
    dst->destCh = ch;
  }

  SET_DIRTY();
  closeWindow();
}

void MixWizard::deleteCurrentMix()
{
  if (editIndex < 0) return;

  std::string summary = summaryText();
  if (confirmationDialog(STR_DELETE_MIX_LINE, summary.c_str())) {
    ::deleteMix(static_cast<uint8_t>(editIndex));
    closeWindow();
  }
}


// ??? Aircraft template wizard ??????????????????????????????????????????????

static constexpr uint8_t TMPL_STICK_RUD = 0;
static constexpr uint8_t TMPL_STICK_ELE = 1;
static constexpr uint8_t TMPL_STICK_THR = 2;
static constexpr uint8_t TMPL_STICK_AIL = 3;

static int tmplInputForStick(uint8_t stick)
{
  for (uint8_t input = 0; input < MAX_STICKS; input++) {
    if (inputMappingChannelOrder(input) == stick) return input;
  }
  return stick;
}

static int16_t tmplSourceForStick(uint8_t stick)
{
  return MIXSRC_FIRST_INPUT + tmplInputForStick(stick);
}

static void tmplDefer(std::function<void()> fn)
{
  lv_timer_create(
      [](lv_timer_t* t) {
        auto* fn = static_cast<std::function<void()>*>(t->user_data);
        if (fn && *fn) (*fn)();
        delete fn;
        lv_timer_del(t);
      },
      0, new std::function<void()>(std::move(fn)));
}

struct AuxSwitchPopupCtx {
  Window* dlg = nullptr;
  lv_timer_t* timer = nullptr;
  bool done = false;
  std::function<void(uint8_t)> onSelect;
};

static void finishAuxSwitchPopup(AuxSwitchPopupCtx* ctx, uint8_t swIdx)
{
  if (!ctx || ctx->done) return;
  ctx->done = true;
  if (ctx->timer) {
    lv_timer_del(ctx->timer);
    ctx->timer = nullptr;
  }
  auto onSelect = ctx->onSelect;
  Window* dlg = ctx->dlg;
  if (onSelect) onSelect(swIdx);
  if (dlg && !dlg->deleted()) dlg->closeWindow();
}

static void openAuxSwitchPopup(uint8_t current,
                               std::function<void(uint8_t)> onSelect)
{
  struct PopupWindow : ModalWindow {
    using ModalWindow::ModalWindow;
    void onCancel() override { closeWindow(); }
  };

  auto dlg = new PopupWindow(true);
  constexpr coord_t POPUP_W = LCD_W * 34 / 100;

  auto form = new Window(dlg, rect_t{});
  form->padAll(PAD_ZERO);
  form->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_ZERO, POPUP_W, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(form->getLvObj(), lv_color_make(0x18, 0x18, 0x18),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(form->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_outline_width(form->getLvObj(), 1, LV_PART_MAIN);
  lv_obj_set_style_outline_color(form->getLvObj(), lv_color_make(0x44, 0x44, 0x44),
                                 LV_PART_MAIN);
  lv_obj_set_style_pad_all(form->getLvObj(), 0, LV_PART_MAIN);
  lv_obj_set_style_max_height(form->getLvObj(), LCD_H * 80 / 100, LV_PART_MAIN);
  lv_obj_center(form->getLvObj());

  auto hdr = new StaticText(form, {0, 0, LV_PCT(100), 0}, STR_SWITCH,
                            COLOR_WHITE_INDEX, FONT(BOLD));
  lv_obj_set_style_bg_color(hdr->getLvObj(), lv_color_make(0x22, 0x22, 0x22),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(hdr->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  hdr->padAll(PAD_SMALL);

  auto list = new Window(form, rect_t{});
  list->padAll(PAD_ZERO);
  list->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_TINY, POPUP_W, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(list->getLvObj(), PAD_SMALL, LV_PART_MAIN);

  auto ctx = new AuxSwitchPopupCtx{dlg, nullptr, false, std::move(onSelect)};
  uint8_t maxSw = switchGetMaxSwitches();
  for (uint8_t i = 0; i < maxSw; i++) {
    char name[8];
    getSwitchName(name, i);
    auto btn = new TextButton(
        list, {0, 0, LV_PCT(100), EdgeTxStyles::UI_ELEMENT_HEIGHT + PAD_SMALL},
        name, [=]() -> uint8_t {
          finishAuxSwitchPopup(ctx, i);
          return 0;
        });
    applyDarkBtnStyle(btn->getLvObj());
    if (i == current) {
      lv_obj_set_style_border_width(btn->getLvObj(), 2, LV_PART_MAIN);
      lv_obj_set_style_border_color(btn->getLvObj(),
                                    lv_color_make(0xFF, 0x8C, 0x00),
                                    LV_PART_MAIN);
    }
  }

  ctx->timer = lv_timer_create(
      [](lv_timer_t* t) {
        auto* ctx = static_cast<AuxSwitchPopupCtx*>(t->user_data);
        if (!ctx || ctx->done) return;
        swsrc_t swtch = getMovedSwitch();
        if (swtch < SWSRC_FIRST_SWITCH || swtch > SWSRC_LAST_SWITCH) return;
        int swIdx = (swtch - SWSRC_FIRST_SWITCH) / 3;
        if (swIdx < 0 || swIdx >= switchGetMaxSwitches()) return;
        finishAuxSwitchPopup(ctx, static_cast<uint8_t>(swIdx));
      },
      100, ctx);

  form->onClosing([ctx]() {
    if (ctx->timer) {
      lv_timer_del(ctx->timer);
      ctx->timer = nullptr;
    }
    delete ctx;
  });
}

MixTemplateWizard::MixTemplateWizard() : Page(ICON_MODEL_MIXER, PAD_ZERO)
{
  setDarkHeader(ICON_MODEL_MIXER);
  header->setTitle(STR_MIX_WIZARD);

  lv_obj_set_style_bg_color(body->getLvObj(), lv_color_make(0x18, 0x18, 0x18),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(body->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_grad_dir(body->getLvObj(), LV_GRAD_DIR_NONE, LV_PART_MAIN);
  lv_obj_set_style_text_color(body->getLvObj(), lv_color_white(), LV_PART_MAIN);
  body->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_SMALL, LCD_W,
                      LCD_H - EdgeTxStyles::MENU_HEADER_HEIGHT);
  body->padAll(PAD_SMALL);

  roleChannel.fill(0xFF);
  syncRoleChannels();

  uint8_t maxSw = switchGetMaxSwitches();
  if (maxSw > 0) {
    for (size_t i = 0; i < multiAuxSwitch.size(); i++) {
      if (multiAuxSwitch[i] >= maxSw)
        multiAuxSwitch[i] = static_cast<uint8_t>(i % maxSw);
    }
  }

  content = new Window(body, rect_t{0, 0, LV_PCT(100), 0});
  content->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_SMALL);
  lv_obj_set_width(content->getLvObj(), lv_pct(100));
  lv_obj_set_flex_grow(content->getLvObj(), 1);
  lv_obj_set_scroll_dir(content->getLvObj(), LV_DIR_VER);
  lv_obj_set_scrollbar_mode(content->getLvObj(), LV_SCROLLBAR_MODE_AUTO);

  navBar = new Window(body, rect_t{0, 0, LV_PCT(100), 0});
  navBar->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
  lv_obj_set_width(navBar->getLvObj(), lv_pct(100));

  backBtn = new TextButton(navBar, rect_t{}, STR_WIZARD_BACK, [=]() {
    prevStep();
    return 0;
  });
  lv_obj_set_flex_grow(backBtn->getLvObj(), 1);
  lv_obj_set_height(backBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
  applyDarkBtnStyle(backBtn->getLvObj());

  nextBtn = new TextButton(navBar, rect_t{}, STR_WIZARD_NEXT, [=]() {
    nextStep();
    return 0;
  });
  lv_obj_set_flex_grow(nextBtn->getLvObj(), 1);
  lv_obj_set_height(nextBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
  applyDarkBtnStyle(nextBtn->getLvObj());

  buildStep();
}

void MixTemplateWizard::onCancel()
{
  closeWindow();
}

Window* MixTemplateWizard::addRow(Window* parent, const char* label)
{
  auto row = new Window(parent, rect_t{});
  row->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
  lv_obj_set_width(row->getLvObj(), lv_pct(100));
  lv_obj_set_height(row->getLvObj(),
                    EdgeTxStyles::UI_ELEMENT_HEIGHT + PAD_SMALL * 2);
  lv_obj_set_style_bg_color(row->getLvObj(), lv_color_make(0x28, 0x28, 0x28),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(row->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(row->getLvObj(), 0, LV_PART_MAIN);
  lv_obj_set_style_radius(row->getLvObj(), 4, LV_PART_MAIN);
  row->padAll(PAD_SMALL);
  lv_obj_set_flex_align(row->getLvObj(), LV_FLEX_ALIGN_START,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  if (label) {
    auto lbl = new StaticText(row, rect_t{}, label, COLOR_WHITE_INDEX);
    lv_obj_set_width(lbl->getLvObj(), lv_pct(46));
    lv_obj_set_style_text_color(lbl->getLvObj(), lv_color_white(), LV_PART_MAIN);
  }
  return row;
}

void MixTemplateWizard::buildStep()
{
  content->clear();
  schematicPanel = nullptr;

  const char* stepTitle = STR_MIX_WIZARD_TYPE;
  switch (currentStep) {
    case STEP_TYPE:
      stepTitle = STR_MIX_WIZARD_TYPE;
      buildTypeStep();
      break;
    case STEP_CONFIG:
      stepTitle = STR_MIX_WIZARD_CONFIG;
      buildConfigStep();
      break;
    case STEP_CHANNELS:
      stepTitle = STR_MIX_WIZARD_CHANNELS;
      buildChannelStep();
      break;
    default:
      stepTitle = STR_MIX_SUMMARY;
      buildSummaryStep();
      break;
  }

  char title[64];
  snprintf(title, sizeof(title), "%d/%d  %s", currentStep + 1, STEP_COUNT,
           stepTitle);
  header->setTitle2(title);

  if (backBtn) backBtn->show(currentStep != STEP_TYPE);
  if (nextBtn)
    nextBtn->setText(currentStep == STEP_SUMMARY ? STR_WIZARD_APPLY
                                                 : STR_WIZARD_NEXT);
}

void MixTemplateWizard::nextStep()
{
  if (currentStep < STEP_SUMMARY) {
    previewOverride = nullptr;
    currentStep = static_cast<Step>(currentStep + 1);
    buildStep();
  } else {
    apply();
  }
}

void MixTemplateWizard::prevStep()
{
  if (currentStep > STEP_TYPE) {
    previewOverride = nullptr;
    currentStep = static_cast<Step>(currentStep - 1);
    buildStep();
  }
}

void MixTemplateWizard::selectType(AircraftType type)
{
  aircraftType = type;
  previewOverride = nullptr;
  if (type == TYPE_GLIDER)
    hasMotor = false;
  else if (type == TYPE_PLANE || type == TYPE_DELTA)
    hasMotor = true;

  resetRoleChannels();
}

const char* MixTemplateWizard::typeInfo() const
{
  switch (aircraftType) {
    case TYPE_PLANE: return STR_WIZARD_TMPL_PLANE_INFO;
    case TYPE_GLIDER: return STR_WIZARD_TMPL_GLIDER_INFO;
    case TYPE_DELTA: return STR_WIZARD_TMPL_DELTA_INFO;
    case TYPE_HELI: return STR_WIZARD_TMPL_HELI_INFO;
    case TYPE_MULTIROTOR: return STR_WIZARD_TMPL_MULTIROTOR_INFO;
  }
  return STR_WIZARD_TMPL_PLANE_INFO;
}

const char* MixTemplateWizard::previewImageFolder() const
{
  switch (aircraftType) {
    case TYPE_PLANE: return "plane";
    case TYPE_GLIDER: return "glider";
    case TYPE_DELTA: return "wing";
    case TYPE_HELI: return "helicopter";
    case TYPE_MULTIROTOR: return "multirotor";
  }
  return "plane";
}

const char* MixTemplateWizard::previewImageFile() const
{
  if (previewOverride) return previewOverride;

  switch (aircraftType) {
    case TYPE_PLANE:
    case TYPE_GLIDER:
      if (currentStep == STEP_TYPE) return "plane.png";
      if (tailType == 0) return "tail-1.png";
      if (tailType == 2) return "tail-3.png";
      if (tailType == 3) return "tail-4.png";
      if (flapCount == 2) return "plane-2f.png";
      if (flapCount == 1) return "plane-1f.png";
      if (ailCount == 2) return "plane-2a.png";
      if (ailCount == 1) return "plane-1a.png";
      return "plane.png";
    case TYPE_DELTA:
      return "plane-2a.png";
    case TYPE_HELI:
      return "type.png";
    case TYPE_MULTIROTOR:
      return "throttle.png";
  }
  return "plane.png";
}

void MixTemplateWizard::showSdPreviewImage(Window* panel)
{
  char path[128];
  snprintf(path, sizeof(path), "/TEMPLATES/1.Wizard/img/%s/%s",
           previewImageFolder(), previewImageFile());

  auto img = new StaticImage(panel,
                             rect_t{0, 0, schematicWidth(), schematicHeight()},
                             path);
  if (img->hasImage()) return;

  img->closeWindow();
  auto placeholder = lv_label_create(panel->getLvObj());
  lv_label_set_text(placeholder, STR_WIZARD_NO_IMAGE);
  lv_obj_set_style_text_color(placeholder, lv_color_make(0x66, 0x66, 0x66),
                              LV_PART_MAIN);
  lv_obj_center(placeholder);
}

void MixTemplateWizard::rebuildSchematicPanel(Window* panel)
{
  if (!panel) return;
  panel->clear();
  showSdPreviewImage(panel);
}

void MixTemplateWizard::refreshPreview()
{
  if (schematicPanel) rebuildSchematicPanel(schematicPanel);
}

void MixTemplateWizard::buildSplitColumns(Window*& controls, Window*& graphic)
{
  const coord_t h = schematicHeight();

  auto page = new Window(content, rect_t{});
  page->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
  lv_obj_set_width(page->getLvObj(), lv_pct(100));
  lv_obj_set_height(page->getLvObj(), h);

  controls = new Window(page, rect_t{});
  controls->setFlexLayout(LV_FLEX_FLOW_COLUMN, PAD_TINY);
  lv_obj_set_height(controls->getLvObj(), h);
  lv_obj_set_flex_grow(controls->getLvObj(), 1);
  lv_obj_set_scroll_dir(controls->getLvObj(), LV_DIR_VER);
  lv_obj_set_scrollbar_mode(controls->getLvObj(), LV_SCROLLBAR_MODE_AUTO);

  graphic = new Window(page, rect_t{});
  lv_obj_set_width(graphic->getLvObj(), schematicWidth());
  lv_obj_set_height(graphic->getLvObj(), h);
  lv_obj_set_style_bg_color(graphic->getLvObj(), lv_color_make(0x22, 0x22, 0x22),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_opa(graphic->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(graphic->getLvObj(), 6, LV_PART_MAIN);
  lv_obj_set_style_border_width(graphic->getLvObj(), 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(graphic->getLvObj(),
                                lv_color_make(0x3A, 0x3A, 0x3A), LV_PART_MAIN);

  schematicPanel = graphic;
  rebuildSchematicPanel(graphic);
}

void MixTemplateWizard::buildTypeStep()
{
  Window* controls = nullptr;
  Window* graphic = nullptr;
  buildSplitColumns(controls, graphic);

  struct TypeItem {
    AircraftType type;
    const char* label;
  };
  const TypeItem items[] = {
      {TYPE_PLANE, STR_WIZARD_TMPL_PLANE},
      {TYPE_GLIDER, STR_WIZARD_TMPL_GLIDER},
      {TYPE_DELTA, STR_WIZARD_TMPL_DELTA},
      {TYPE_HELI, STR_WIZARD_TMPL_HELI},
      {TYPE_MULTIROTOR, STR_WIZARD_TMPL_MULTIROTOR},
  };
  const int count = static_cast<int>(sizeof(items) / sizeof(items[0]));

  lv_obj_t* focused = nullptr;
  lv_obj_t* selectedBtn = nullptr;
  Window* row = nullptr;
  for (int i = 0; i < count; i++) {
    if ((i % 2) == 0) {
      row = new Window(controls, rect_t{});
      row->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_SMALL);
      lv_obj_set_width(row->getLvObj(), lv_pct(100));
      lv_obj_set_height(row->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
    }
    auto btn = new TextButton(row, rect_t{}, items[i].label, [=]() {
      tmplDefer([this, type = items[i].type]() {
        selectType(type);
        buildStep();
      });
      return 0;
    });
    lv_obj_set_flex_grow(btn->getLvObj(), 1);
    lv_obj_set_height(btn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
    applyDarkBtnStyle(btn->getLvObj());
    if (items[i].type == aircraftType) {
      lv_obj_set_style_border_width(btn->getLvObj(), 2, LV_PART_MAIN);
      lv_obj_set_style_border_color(btn->getLvObj(),
                                    lv_color_make(0xFF, 0x8C, 0x00),
                                    LV_PART_MAIN);
      lv_obj_set_style_text_color(btn->getLvObj(),
                                  lv_color_make(0xFF, 0x8C, 0x00), LV_PART_MAIN);
      selectedBtn = btn->getLvObj();
    }
    if (!focused) focused = btn->getLvObj();
  }
  if (count % 2 != 0) {
    auto spacer = new Window(row, rect_t{});
    lv_obj_set_flex_grow(spacer->getLvObj(), 1);
  }

  auto info = new StaticText(controls, rect_t{}, typeInfo(), COLOR_WHITE_INDEX,
                             FONT(XS));
  lv_obj_set_width(info->getLvObj(), lv_pct(100));
  lv_obj_set_style_text_color(info->getLvObj(), lv_color_white(), LV_PART_MAIN);

  lv_group_focus_obj(selectedBtn ? selectedBtn : focused);
}

void MixTemplateWizard::buildConfigStep()
{
  Window* controls = nullptr;
  Window* graphic = nullptr;
  buildSplitColumns(controls, graphic);

  auto infoLbl = new StaticText(controls, rect_t{}, typeInfo(),
                                COLOR_WHITE_INDEX, FONT(XS));
  lv_obj_set_width(infoLbl->getLvObj(), lv_pct(100));
  lv_obj_set_style_text_color(infoLbl->getLvObj(), lv_color_white(),
                              LV_PART_MAIN);

  lv_obj_t* firstFocus = nullptr;

  auto addToggle = [&](const char* label, std::function<uint8_t()> get,
                       std::function<void(uint8_t)> set) {
    auto row = addRow(controls, label);
    auto toggle = new ToggleSwitch(
        row, rect_t{}, std::move(get),
        [=, set = std::move(set)](uint8_t value) {
          set(value);
          syncRoleChannels();
          refreshPreview();
        });
    lv_obj_set_height(toggle->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
    lv_obj_set_flex_grow(toggle->getLvObj(), 1);
    if (!firstFocus) firstFocus = toggle->getLvObj();
  };

  auto addChoice = [&](const char* label, std::vector<std::string> values,
                       std::function<int()> get,
                       std::function<void(int)> set) {
    auto row = addRow(controls, label);
    auto choice = new Choice(
        row, rect_t{}, values, 0, static_cast<int>(values.size()) - 1,
        std::move(get), [=, set = std::move(set)](int value) {
          set(value);
          syncRoleChannels();
          refreshPreview();
        });
    lv_obj_set_flex_grow(choice->getLvObj(), 1);
    lv_obj_set_height(choice->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
    applyDarkBtnStyle(choice->getLvObj());
    if (!firstFocus) firstFocus = choice->getLvObj();
  };

  if (aircraftType == TYPE_PLANE || aircraftType == TYPE_GLIDER) {
    addToggle(
        STR_WIZARD_MOTOR_LABEL,
        [=]() -> uint8_t { return hasMotor ? 1 : 0; },
        [=](uint8_t value) {
          hasMotor = value != 0;
          previewOverride = hasMotor ? "prop.png" : "plane.png";
        });

    addChoice(
        STR_WIZARD_AIL_COUNT,
        {STR_WIZARD_AIL_NONE, STR_WIZARD_AIL_ONE, STR_WIZARD_AIL_TWO},
        [=]() { return static_cast<int>(ailCount); },
        [=](int value) {
          ailCount = static_cast<uint8_t>(value);
          previewOverride = ailCount == 2   ? "plane-2a.png"
                            : ailCount == 1 ? "plane-1a.png"
                                            : "plane.png";
        });

    addChoice(
        STR_WIZARD_TAIL_TYPE,
        {STR_WIZARD_TAIL_T0, STR_WIZARD_TAIL_T1, STR_WIZARD_TAIL_T2,
         STR_WIZARD_TAIL_T3},
        [=]() { return static_cast<int>(tailType); },
        [=](int value) {
          tailType = static_cast<uint8_t>(value);
          switch (tailType) {
            case 0: previewOverride = "tail-1.png"; break;
            case 1: previewOverride = "tail-2.png"; break;
            case 2: previewOverride = "tail-3.png"; break;
            default: previewOverride = "tail-4.png"; break;
          }
        });

    addChoice(
        STR_WIZARD_FLAPS,
        {STR_WIZARD_FLAP_NO, STR_WIZARD_FLAP_ONE, STR_WIZARD_FLAP_TWO},
        [=]() { return static_cast<int>(flapCount); },
        [=](int value) {
          flapCount = static_cast<uint8_t>(value);
          previewOverride = flapCount == 2   ? "plane-2f.png"
                            : flapCount == 1 ? "plane-1f.png"
                                             : "plane.png";
        });

    addToggle(
        STR_WIZARD_GEAR, [=]() -> uint8_t { return hasGear ? 1 : 0; },
        [=](uint8_t value) {
          hasGear = value != 0;
          previewOverride = "plane.png";
        });
  } else if (aircraftType == TYPE_DELTA) {
    addToggle(
        STR_WIZARD_MOTOR_LABEL,
        [=]() -> uint8_t { return hasMotor ? 1 : 0; },
        [=](uint8_t value) {
          hasMotor = value != 0;
          previewOverride = hasMotor ? "prop.png" : "plane-2a.png";
        });
  } else if (aircraftType == TYPE_MULTIROTOR) {
    const char* auxLabels[4] = {
        STR_MIX_WIZARD_AUX1, STR_MIX_WIZARD_AUX2,
        STR_MIX_WIZARD_AUX3, STR_MIX_WIZARD_AUX4,
    };
    for (int i = 0; i < 4; i++) {
      auto row = addRow(controls, auxLabels[i]);
      char name[8];
      getSwitchName(name, multiAuxSwitch[i]);
      auto btn = new TextButton(row, rect_t{}, name);
      lv_obj_set_flex_grow(btn->getLvObj(), 1);
      lv_obj_set_height(btn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
      applyDarkBtnStyle(btn->getLvObj());
      btn->setPressHandler([=]() -> uint8_t {
        openAuxSwitchPopup(multiAuxSwitch[i], [=](uint8_t swIdx) {
          multiAuxSwitch[i] = swIdx;
          char swName[8];
          getSwitchName(swName, swIdx);
          if (btn && !btn->deleted()) btn->setText(swName);
        });
        return 0;
      });
      if (!firstFocus) firstFocus = btn->getLvObj();
    }
  }

  if (firstFocus)
    lv_group_focus_obj(firstFocus);
  else
    lv_group_focus_obj(nextBtn->getLvObj());
}

std::vector<MixTemplateWizard::RoleEntry> MixTemplateWizard::activeRoles() const
{
  std::vector<RoleEntry> roles;
  auto add = [&](Role role, const char* label) {
    roles.push_back({static_cast<uint8_t>(role), label});
  };

  switch (aircraftType) {
    case TYPE_PLANE:
    case TYPE_GLIDER:
      if (hasMotor) add(ROLE_MOTOR, STR_WIZARD_MT_CH);
      if (ailCount >= 1) add(ROLE_AIL_A, STR_WIZARD_AIL_R);
      if (ailCount >= 2) add(ROLE_AIL_B, STR_WIZARD_AIL_L);
      if (tailType == 0) {
        add(ROLE_TAIL_A, STR_WIZARD_ELEV_CH);
      } else if (tailType == 1) {
        add(ROLE_TAIL_A, STR_WIZARD_ELEV_CH);
        add(ROLE_TAIL_B, STR_WIZARD_RUDD_CH);
      } else if (tailType == 2) {
        add(ROLE_TAIL_A, STR_WIZARD_ELEV_CH);
        add(ROLE_TAIL_B, STR_WIZARD_RUDD_CH);
        add(ROLE_TAIL_C, STR_WIZARD_ELEV2_CH);
      } else {
        add(ROLE_TAIL_A, STR_WIZARD_VTAIL_R);
        add(ROLE_TAIL_B, STR_WIZARD_VTAIL_L);
      }
      if (flapCount >= 1) add(ROLE_FLAP_A, STR_WIZARD_FLAP_R);
      if (flapCount >= 2) add(ROLE_FLAP_B, STR_WIZARD_FLAP_L);
      if (hasGear) add(ROLE_GEAR, STR_WIZARD_GEAR_CH);
      break;

    case TYPE_DELTA:
      if (hasMotor) add(ROLE_MOTOR, STR_WIZARD_MT_CH);
      add(ROLE_ELEVON_A, STR_WIZARD_ELEVON_A);
      add(ROLE_ELEVON_B, STR_WIZARD_ELEVON_B);
      break;

    case TYPE_HELI:
      add(ROLE_HELI_THR, STR_WIZARD_THR_CH);
      add(ROLE_HELI_AIL, STR_WIZARD_ROLL_CH);
      add(ROLE_HELI_ELE, STR_WIZARD_NICK_CH);
      add(ROLE_HELI_RUD, STR_WIZARD_RUDD_CH);
      add(ROLE_HELI_PITCH, STR_WIZARD_PITCH_CH);
      break;

    case TYPE_MULTIROTOR:
      add(ROLE_MULTI_THR, STR_WIZARD_THR_CH);
      add(ROLE_MULTI_ROLL, STR_WIZARD_ROLL_CH);
      add(ROLE_MULTI_PITCH, STR_WIZARD_PITCH_CH);
      add(ROLE_MULTI_YAW, STR_WIZARD_YAW_CH);
      add(ROLE_MULTI_AUX1, STR_MIX_WIZARD_AUX1);
      add(ROLE_MULTI_AUX2, STR_MIX_WIZARD_AUX2);
      add(ROLE_MULTI_AUX3, STR_MIX_WIZARD_AUX3);
      add(ROLE_MULTI_AUX4, STR_MIX_WIZARD_AUX4);
      break;
  }

  return roles;
}

int MixTemplateWizard::preferredChannel(Role role) const
{
  auto stickCh = [](uint8_t stick) { return tmplInputForStick(stick); };
  switch (role) {
    case ROLE_MOTOR:
    case ROLE_HELI_THR:
    case ROLE_MULTI_THR:
      return stickCh(TMPL_STICK_THR);
    case ROLE_AIL_A:
    case ROLE_ELEVON_A:
    case ROLE_HELI_AIL:
    case ROLE_MULTI_ROLL:
      return stickCh(TMPL_STICK_AIL);
    case ROLE_ELEVON_B:
      // second elevon follows the aileron channel, like the model wizard
      return stickCh(TMPL_STICK_AIL) + 1;
    case ROLE_TAIL_A:
    case ROLE_HELI_ELE:
    case ROLE_MULTI_PITCH:
      return stickCh(TMPL_STICK_ELE);
    case ROLE_TAIL_B:
    case ROLE_HELI_RUD:
    case ROLE_MULTI_YAW:
      return stickCh(TMPL_STICK_RUD);
    case ROLE_HELI_PITCH:
      return 5;
    default:
      return -1;
  }
}

void MixTemplateWizard::autoAssignChannels()
{
  roleChannel.fill(0xFF);
  auto roles = activeRoles();
  bool used[MAX_OUTPUT_CHANNELS] = {};
  for (const auto& entry : roles) {
    int pref = preferredChannel(static_cast<Role>(entry.role));
    if (pref >= 0 && pref < MAX_OUTPUT_CHANNELS && !used[pref]) {
      roleChannel[entry.role] = static_cast<uint8_t>(pref);
      used[pref] = true;
    }
  }
  for (const auto& entry : roles) {
    if (roleChannel[entry.role] < MAX_OUTPUT_CHANNELS) continue;
    for (int ch = 0; ch < MAX_OUTPUT_CHANNELS; ch++) {
      if (!used[ch]) {
        roleChannel[entry.role] = static_cast<uint8_t>(ch);
        used[ch] = true;
        break;
      }
    }
    if (roleChannel[entry.role] >= MAX_OUTPUT_CHANNELS)
      roleChannel[entry.role] = 0;
  }
}

void MixTemplateWizard::resetRoleChannels()
{
  autoAssignChannels();
}

void MixTemplateWizard::syncRoleChannels()
{
  auto roles = activeRoles();
  bool used[MAX_OUTPUT_CHANNELS] = {};
  for (const auto& entry : roles) {
    uint8_t ch = roleChannel[entry.role];
    if (ch < MAX_OUTPUT_CHANNELS && !used[ch]) {
      used[ch] = true;
    } else {
      // unassigned or duplicated by a re-enabled role: reassign below
      roleChannel[entry.role] = 0xFF;
    }
  }
  for (const auto& entry : roles) {
    if (roleChannel[entry.role] < MAX_OUTPUT_CHANNELS) continue;
    int pref = preferredChannel(static_cast<Role>(entry.role));
    if (pref >= 0 && pref < MAX_OUTPUT_CHANNELS && !used[pref]) {
      roleChannel[entry.role] = static_cast<uint8_t>(pref);
      used[pref] = true;
      continue;
    }
    for (int ch = 0; ch < MAX_OUTPUT_CHANNELS; ch++) {
      if (!used[ch]) {
        roleChannel[entry.role] = static_cast<uint8_t>(ch);
        used[ch] = true;
        break;
      }
    }
    if (roleChannel[entry.role] >= MAX_OUTPUT_CHANNELS)
      roleChannel[entry.role] = 0;
  }
}

coord_t MixTemplateWizard::schematicWidth() const
{
  return LCD_W * 42 / 100;
}

coord_t MixTemplateWizard::schematicHeight() const
{
  coord_t h = LCD_H - EdgeTxStyles::MENU_HEADER_HEIGHT -
              EdgeTxStyles::UI_ELEMENT_HEIGHT - PAD_SMALL * 8;
  if (h < 120) h = 120;
  return h;
}

void MixTemplateWizard::buildChannelStep()
{
  Window* controls = nullptr;
  Window* graphic = nullptr;
  buildSplitColumns(controls, graphic);

  auto autoBtn = new TextButton(controls, rect_t{},
                                STR_MIX_WIZARD_AUTO_ASSIGN, [=]() {
                                  autoAssignChannels();
                                  return 0;
                                });
  lv_obj_set_width(autoBtn->getLvObj(), lv_pct(100));
  lv_obj_set_height(autoBtn->getLvObj(), EdgeTxStyles::UI_ELEMENT_HEIGHT);
  applyDarkBtnStyle(autoBtn->getLvObj());

  std::vector<std::string> channelNames;
  for (uint8_t ch = 0; ch < MAX_OUTPUT_CHANNELS; ch++) {
    channelNames.emplace_back(getSourceString(MIXSRC_FIRST_CH + ch));
  }

  lv_obj_t* firstFocus = nullptr;
  for (const auto& entry : activeRoles()) {
    uint8_t role = entry.role;
    auto row = new Window(controls, rect_t{});
    row->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_TINY);
    lv_obj_set_width(row->getLvObj(), lv_pct(100));
    lv_obj_set_height(row->getLvObj(),
                      EdgeTxStyles::UI_ELEMENT_HEIGHT + PAD_TINY * 2);
    lv_obj_set_style_bg_color(row->getLvObj(), lv_color_make(0x28, 0x28, 0x28),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(row->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(row->getLvObj(), 0, LV_PART_MAIN);
    lv_obj_set_style_radius(row->getLvObj(), 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row->getLvObj(), PAD_TINY, LV_PART_MAIN);
    lv_obj_set_flex_align(row->getLvObj(), LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    auto lbl = new StaticText(row, rect_t{}, entry.label, COLOR_WHITE_INDEX,
                              FONT(XS));
    lv_obj_set_width(lbl->getLvObj(), lv_pct(42));
    lv_obj_set_style_text_color(lbl->getLvObj(), lv_color_white(), LV_PART_MAIN);

    auto choice = new Choice(
        row, rect_t{}, channelNames, 0,
        static_cast<int>(channelNames.size()) - 1,
        [=]() { return static_cast<int>(roleChannel[role]); },
        [=](int value) {
          if (value >= 0 && value < MAX_OUTPUT_CHANNELS) {
            roleChannel[role] = static_cast<uint8_t>(value);
          }
        });
    choice->setAvailableHandler([this, role](int value) {
      if (value == roleChannel[role]) return true;
      for (const auto& other : activeRoles()) {
        if (other.role != role && roleChannel[other.role] == value)
          return false;
      }
      return true;
    });
    lv_obj_set_flex_grow(choice->getLvObj(), 1);
    lv_obj_set_height(choice->getLvObj(),
                      EdgeTxStyles::UI_ELEMENT_HEIGHT - PAD_TINY * 2);
    applyDarkBtnStyle(choice->getLvObj());
    if (!firstFocus) firstFocus = choice->getLvObj();
  }

  if (firstFocus) lv_group_focus_obj(firstFocus);
}

std::vector<MixTemplateWizard::GeneratedMix>
MixTemplateWizard::buildGeneratedMixes() const
{
  std::vector<GeneratedMix> lines;
  auto add = [&](uint8_t channel, int16_t source, int weight,
                 const char* name, uint8_t mltpx = MLTPX_ADD) {
    if (channel >= MAX_OUTPUT_CHANNELS) return;
    lines.push_back({channel, source, static_cast<int8_t>(weight), mltpx, name});
  };
  auto stickSrc = [](uint8_t stick) { return tmplSourceForStick(stick); };

  switch (aircraftType) {
    case TYPE_PLANE:
    case TYPE_GLIDER:
      if (hasMotor)
        add(roleChannel[ROLE_MOTOR], stickSrc(TMPL_STICK_THR), 100, "Motor");
      if (ailCount >= 1)
        add(roleChannel[ROLE_AIL_A], stickSrc(TMPL_STICK_AIL), 100,
            ailCount == 1 ? "Ail" : "AilR");
      if (ailCount >= 2)
        add(roleChannel[ROLE_AIL_B], stickSrc(TMPL_STICK_AIL), -100, "AilL");

      if (tailType == 0) {
        add(roleChannel[ROLE_TAIL_A], stickSrc(TMPL_STICK_ELE), 100, "Elev");
      } else if (tailType == 1) {
        add(roleChannel[ROLE_TAIL_A], stickSrc(TMPL_STICK_ELE), 100, "Elev");
        add(roleChannel[ROLE_TAIL_B], stickSrc(TMPL_STICK_RUD), 100, "Rudder");
      } else if (tailType == 2) {
        add(roleChannel[ROLE_TAIL_A], stickSrc(TMPL_STICK_ELE), 100, "ElevR");
        add(roleChannel[ROLE_TAIL_B], stickSrc(TMPL_STICK_RUD), 100, "Rudder");
        add(roleChannel[ROLE_TAIL_C], stickSrc(TMPL_STICK_ELE), 100, "ElevL");
      } else {
        add(roleChannel[ROLE_TAIL_A], stickSrc(TMPL_STICK_ELE), 50, "VEleR");
        add(roleChannel[ROLE_TAIL_A], stickSrc(TMPL_STICK_RUD), 50, "VRudR");
        add(roleChannel[ROLE_TAIL_B], stickSrc(TMPL_STICK_ELE), 50, "VEleL");
        add(roleChannel[ROLE_TAIL_B], stickSrc(TMPL_STICK_RUD), -50, "VRudL");
      }

      if (flapCount >= 1)
        add(roleChannel[ROLE_FLAP_A], MIXSRC_FIRST_SWITCH, 100,
            flapCount == 1 ? "Flaps" : "FlapR");
      if (flapCount >= 2)
        add(roleChannel[ROLE_FLAP_B], MIXSRC_FIRST_SWITCH, 100, "FlapL");
      if (hasGear)
        add(roleChannel[ROLE_GEAR], MIXSRC_FIRST_SWITCH + 3, 100, "Gear");
      break;

    case TYPE_DELTA:
      if (hasMotor)
        add(roleChannel[ROLE_MOTOR], stickSrc(TMPL_STICK_THR), 100, "Motor");
      add(roleChannel[ROLE_ELEVON_A], stickSrc(TMPL_STICK_ELE), 50, "ele-R");
      add(roleChannel[ROLE_ELEVON_A], stickSrc(TMPL_STICK_AIL), -50, "ail-R");
      add(roleChannel[ROLE_ELEVON_B], stickSrc(TMPL_STICK_ELE), 50, "ele-L");
      add(roleChannel[ROLE_ELEVON_B], stickSrc(TMPL_STICK_AIL), 50, "ail-L");
      break;

    case TYPE_HELI:
      add(roleChannel[ROLE_HELI_THR], stickSrc(TMPL_STICK_THR), 100, "Thr");
      add(roleChannel[ROLE_HELI_AIL], stickSrc(TMPL_STICK_AIL), 100, "Ail");
      add(roleChannel[ROLE_HELI_ELE], stickSrc(TMPL_STICK_ELE), 100, "Ele");
      add(roleChannel[ROLE_HELI_RUD], stickSrc(TMPL_STICK_RUD), 100, "Rud");
      add(roleChannel[ROLE_HELI_PITCH], stickSrc(TMPL_STICK_THR), 100, "Pitch");
      break;

    case TYPE_MULTIROTOR: {
      add(roleChannel[ROLE_MULTI_THR], stickSrc(TMPL_STICK_THR), 100, "Thr");
      add(roleChannel[ROLE_MULTI_ROLL], stickSrc(TMPL_STICK_AIL), 100, "Roll");
      add(roleChannel[ROLE_MULTI_PITCH], stickSrc(TMPL_STICK_ELE), 100, "Pitch");
      add(roleChannel[ROLE_MULTI_YAW], stickSrc(TMPL_STICK_RUD), 100, "Yaw");
      static const Role auxRoles[4] = {
          ROLE_MULTI_AUX1, ROLE_MULTI_AUX2,
          ROLE_MULTI_AUX3, ROLE_MULTI_AUX4,
      };
      static const char* auxNames[4] = {"Aux1", "Aux2", "Aux3", "Aux4"};
      for (int i = 0; i < 4; i++) {
        add(roleChannel[auxRoles[i]],
            MIXSRC_FIRST_SWITCH + multiAuxSwitch[i], 100, auxNames[i]);
      }
      break;
    }
  }

  std::stable_sort(lines.begin(), lines.end(),
                   [](const GeneratedMix& a, const GeneratedMix& b) {
                     return a.channel < b.channel;
                   });
  return lines;
}

std::string MixTemplateWizard::formatSummaryLine(const GeneratedMix& mix) const
{
  char weight[16];
  getValueOrSrcVarString(weight, sizeof(weight), makeSourceNumVal(mix.weight),
                         0, "%");
  char line[128];
  if (mix.name && mix.name[0]) {
    snprintf(line, sizeof(line), "CH%u  %s  %s  %s",
             static_cast<unsigned>(mix.channel) + 1,
             getSourceString(mix.source), weight, mix.name);
  } else {
    snprintf(line, sizeof(line), "CH%u  %s  %s",
             static_cast<unsigned>(mix.channel) + 1,
             getSourceString(mix.source), weight);
  }
  return std::string(line);
}

void MixTemplateWizard::buildSummaryStep()
{
  Window* controls = nullptr;
  Window* graphic = nullptr;
  buildSplitColumns(controls, graphic);

  auto intro = new StaticText(controls, rect_t{}, STR_WIZARD_REVIEW,
                              COLOR_WHITE_INDEX, FONT(XS));
  lv_obj_set_width(intro->getLvObj(), lv_pct(100));
  lv_obj_set_style_text_color(intro->getLvObj(), lv_color_white(), LV_PART_MAIN);

  auto mixes = buildGeneratedMixes();
  for (const auto& mix : mixes) {
    auto card = new Window(controls, rect_t{});
    card->setFlexLayout(LV_FLEX_FLOW_ROW, PAD_TINY);
    lv_obj_set_width(card->getLvObj(), lv_pct(100));
    lv_obj_set_height(card->getLvObj(), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card->getLvObj(), lv_color_make(0x28, 0x28, 0x28),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card->getLvObj(), LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card->getLvObj(), 0, LV_PART_MAIN);
    lv_obj_set_style_radius(card->getLvObj(), 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card->getLvObj(), PAD_SMALL, LV_PART_MAIN);

    auto lbl = new StaticText(card, rect_t{}, formatSummaryLine(mix),
                              COLOR_WHITE_INDEX, FONT(XS));
    lv_obj_set_width(lbl->getLvObj(), lv_pct(100));
    lv_obj_set_style_text_color(lbl->getLvObj(), lv_color_white(), LV_PART_MAIN);
  }

  lv_group_focus_obj(nextBtn->getLvObj());
}

void MixTemplateWizard::apply()
{
  auto mixes = buildGeneratedMixes();
  if (mixes.empty()) {
    closeWindow();
    return;
  }

  if (getMixCount() > 0 &&
      !confirmationDialog(STR_WARNING, STR_MIX_WIZARD_OVERWRITE)) {
    return;
  }

  while (getMixCount() > 0) ::deleteMix(0);

  for (const auto& line : mixes) {
    uint8_t idx = getMixCount();
    ::insertMix(idx, line.channel);
    MixData* mix = mixAddress(idx);
    if (!mix) continue;
    mix->destCh = line.channel;
    mix->srcRaw = line.source;
    mix->weight = makeSourceNumVal(line.weight);
    mix->mltpx = line.mltpx;
    strncpy(mix->name, line.name, sizeof(mix->name) - 1);
    mix->name[sizeof(mix->name) - 1] = '\0';
  }

  SET_DIRTY();
  closeWindow();
}
