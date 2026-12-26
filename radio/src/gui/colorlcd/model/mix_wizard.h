/*
 * Copyright (C) EdgeTX
 *
 * License GPLv2: http://www.gnu.org/licenses/gpl-2.0.html
 */

#pragma once

#include <array>
#include <string>
#include <vector>

#include "edgetx.h"
#include "page.h"

class StaticText;
class TextButton;
class Window;

// Step-by-step graphical mixer editor. Edits a temporary copy of MixData and
// only writes it back to the model on Apply, so cancelling is side-effect free.
class MixWizard : public Page
{
 public:
  // editIndex < 0: create a new mix (channel is an optional preselect)
  // editIndex >= 0: edit the existing mix; its output channel stays fixed
  MixWizard(int16_t channel, int16_t editIndex);

  void onCancel() override;

#if defined(DEBUG_WINDOWS)
  std::string getName() const override { return "MixWizard"; }
#endif

 protected:
  static constexpr int STEP_COUNT = 5;

  MixData tempMix;
  int16_t editIndex;
  uint8_t channel;
  int currentStep = 0;

  Window* content = nullptr;
  Window* navBar = nullptr;
  TextButton* backBtn = nullptr;
  TextButton* nextBtn = nullptr;

  void buildStep();
  void buildChannelStep();
  void buildSourceStep();
  void buildWeightStep();
  void buildSwitchStep();
  void buildSummaryStep();

  void nextStep();
  void prevStep();
  void apply();

  bool hasPriorMixOnChannel() const;
  std::string summaryText() const;
  void deleteCurrentMix();

  Window* addRow(const char* label);
};

// Aircraft-template mixer wizard. Lets the user pick an aircraft type, map the
// control surfaces to output channels on a schematic, and generates the
// corresponding mixer lines.
class MixTemplateWizard : public Page
{
 public:
  MixTemplateWizard();

  void onCancel() override;

#if defined(DEBUG_WINDOWS)
  std::string getName() const override { return "MixTemplateWizard"; }
#endif

 protected:
  enum AircraftType : uint8_t {
    TYPE_PLANE,
    TYPE_GLIDER,
    TYPE_DELTA,
    TYPE_HELI,
    TYPE_MULTIROTOR,
  };

  enum Step : uint8_t {
    STEP_TYPE,
    STEP_CONFIG,
    STEP_CHANNELS,
    STEP_SUMMARY,
    STEP_COUNT,
  };

  enum Role : uint8_t {
    ROLE_MOTOR,
    ROLE_AIL_A,
    ROLE_AIL_B,
    ROLE_TAIL_A,
    ROLE_TAIL_B,
    ROLE_TAIL_C,
    ROLE_FLAP_A,
    ROLE_FLAP_B,
    ROLE_GEAR,
    ROLE_ELEVON_A,
    ROLE_ELEVON_B,
    ROLE_HELI_THR,
    ROLE_HELI_AIL,
    ROLE_HELI_ELE,
    ROLE_HELI_RUD,
    ROLE_HELI_PITCH,
    ROLE_MULTI_THR,
    ROLE_MULTI_ROLL,
    ROLE_MULTI_PITCH,
    ROLE_MULTI_YAW,
    ROLE_MULTI_AUX1,
    ROLE_MULTI_AUX2,
    ROLE_MULTI_AUX3,
    ROLE_MULTI_AUX4,
    ROLE_COUNT,
  };

  struct RoleEntry {
    uint8_t role;
    const char* label;
  };

  struct GeneratedMix {
    uint8_t channel;
    int16_t source;
    int8_t weight;
    uint8_t mltpx;
    const char* name;
  };

  AircraftType aircraftType = TYPE_PLANE;
  Step currentStep = STEP_TYPE;

  bool hasMotor = true;
  uint8_t ailCount = 1;
  uint8_t tailType = 1;
  uint8_t flapCount = 0;
  bool hasGear = false;
  std::array<uint8_t, 4> multiAuxSwitch{0, 1, 2, 3};

  std::array<uint8_t, ROLE_COUNT> roleChannel{};
  const char* previewOverride = nullptr;

  Window* content = nullptr;
  Window* navBar = nullptr;
  Window* schematicPanel = nullptr;
  TextButton* backBtn = nullptr;
  TextButton* nextBtn = nullptr;

  void buildStep();
  void buildTypeStep();
  void buildConfigStep();
  void buildChannelStep();
  void buildSummaryStep();
  void buildSplitColumns(Window*& controls, Window*& graphic);
  void rebuildSchematicPanel(Window* panel);
  void refreshPreview();
  void showSdPreviewImage(Window* panel);
  const char* previewImageFolder() const;
  const char* previewImageFile() const;
  const char* typeInfo() const;

  void nextStep();
  void prevStep();
  void selectType(AircraftType type);
  void apply();

  std::vector<RoleEntry> activeRoles() const;
  int preferredChannel(Role role) const;
  void resetRoleChannels();
  void syncRoleChannels();
  void autoAssignChannels();

  std::vector<GeneratedMix> buildGeneratedMixes() const;
  std::string formatSummaryLine(const GeneratedMix& mix) const;

  Window* addRow(Window* parent, const char* label);

  coord_t schematicWidth() const;
  coord_t schematicHeight() const;
};
