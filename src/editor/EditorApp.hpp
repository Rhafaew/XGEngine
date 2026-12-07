#pragma once
#include "editor/EditorLayout.hpp"

#include "editor/EditorMessages.hpp"
#include "editor/EditorPersistence.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/ProjectHealth.hpp"
#include "editor/ResourceMove.hpp"
#include "editor/ModelPlacement.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/RecentProjects.hpp"
#include "editor/RecoveryStore.hpp"
#include "editor/TransformTools.hpp"
#include "editor/ViewportControls.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneRenderer.hpp"
#include "editor/EditorSimulation.hpp"
#include "editor/SceneEdits.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <future>
namespace editor {
struct MaterialComparison;
}
namespace game { class SceneProgress; }
namespace editor {
class EditorApp {
public:
  explicit EditorApp(const std::filesystem::path &initial,
                     const std::filesystem::path &layoutFile = userLayoutFile(),
                     bool audioOutput = false);
  ~EditorApp();
  void frame(float dt);
  void requestClose();
  bool quitting() const { return quit_; }
  bool hasDocument() const { return hasDocument_; }
  void play();
  void exportPerformance(const std::filesystem::path &file) const { frameHistory_.exportCsv(file); }
  void frameMeasured(double wall,double editorCpu,double backendCpu,double present) {
    frameHistory_.record({wall,std::max(0.0,editorCpu-viewportCpuMs_),viewportCpuMs_+backendCpu,present});
  }

private:
  bool repairOpen_ = false, repairMissing_ = false;
  int repairRow_ = -1;
  RepairIndex repairIndex_;
  std::optional<ResourceMove> movePreview_;
  std::array<char,1024> moveDestination_{};
  std::string moveError_;
  void confirmResourceMove();
  void resourceMovePanel();
  std::future<RepairIndex> repairScan_;
  std::filesystem::path repairProject_;
  std::array<char, 256> repairSearch_{};
  std::set<std::string> repairSelected_;
  std::optional<Replacement> replacement_;
  Texture2D repairThumbnail_{};
  std::string repairMessage_;
  void beginRepair(const std::filesystem::path &project, const std::string &filter = {});
  void resetRepairSelection();
  void chooseReplacement(const RepairRow &row);
  void confirmRepair(const RepairRow &row);
  void repairPanel();
  bool healthOpen_=false,healthCloseRequested_=false;
  std::optional<HealthReport> healthReport_;
  std::future<HealthReport> healthCheck_;
  std::future<std::filesystem::path> healthCopy_;
  std::atomic<bool> healthCancel_{false};
  std::atomic<float> healthProgress_{0};
  std::string healthError_;
  std::filesystem::path healthCopied_;
  bool healthBusy() const {return healthCheck_.valid()||healthCopy_.valid();}
  void healthPanel();
  void pollHealth();
  void startHealthCheck();
  void startHealthCopy(const std::filesystem::path &destination);
  engine::FrameHistory frameHistory_;
  double viewportCpuMs_=0;
  bool performanceOpen_=false, inspectionCollisions_=false;
  std::string performanceError_;
  std::unique_ptr<MaterialComparison> comparison_;
  bool compareOrm_ = false;
  void performancePanel();
  friend struct EditorWorkflowTest;
  enum class Action {
    None,
    New,
    Open,
    NewProject,
    OpenProject,
    OpenSelected,
    OpenSelectedProject,
    Demo,
    IntegratedDemo,
    Recover,
    Quit
  };
  bool home_ = true, hasDocument_ = false;
  RecentProjects recents_;
  std::filesystem::path recentsFile_;
  std::array<char, 128> recentSearch_{};
  void homePanel();
  void unsavedDialog();
  void rememberProject();
  void removeRecent(const std::filesystem::path &file);
  std::filesystem::path recoveryRoot_;
  std::unique_ptr<RecoveryStore> recovery_;
  RecoveryList recoveryList_;
  std::string recoveryId_, recoveryError_;
  float recoveryElapsed_ = 0;
  bool recoveryOpen_ = false, recoveryRequested_ = false;
  void refreshRecovery(bool prompt);
  void updateRecovery(float dt);
  void checkpointRecovery();
  void clearRecovery();
  void restoreRecovery();
  void recoveryDialog();
  engine::SceneDocument document_;
  engine::SceneRenderer renderer_;
  EditorSimulation simulation_;
  Camera3D camera_{{9, 7, 12}, {0, .8f, 0}, {0, 1, 0}, 55, CAMERA_PERSPECTIVE};
  ViewportNavigation navigation_;
  RenderTexture2D viewport_{};
  std::filesystem::path path_, requestedPath_;
  std::optional<engine::ProjectDocument> project_;
  std::optional<FileRevision> sceneRevision_, projectRevision_;
  std::optional<engine::ProjectDocument> sceneProjectOnCreate_;
  std::optional<FileRevision> sceneProjectRevisionOnCreate_;
  bool exportPopup_ = false;
  DistributionBuild distribution_;
  BuildSettings buildSettings_;
  FileRevision buildSettingsRevision_;
  std::filesystem::path buildRuntime_;
  std::array<char, 2048> buildSourceInput_{};
  std::string buildConfigError_;
  bool buildShowLog_ = false, buildReported_ = false, closeAfterBuild_ = false;
  void beginDistribution();
  void startDistribution(bool compile, bool exportGame);
  void pollDistribution();
  enum class SceneDialog { None, New, Rename };
  SceneDialog sceneDialog_ = SceneDialog::None;
  bool openSceneDialog_ = false, sceneNeedsLocation_ = true;
  std::array<char, 256> sceneNameInput_{};
  std::string sceneNameError_;
  void beginSceneDialog(SceneDialog dialog);
  void sceneNameDialog();
  void openProject(const std::filesystem::path &file);
  void projectMenu();
  void exportDialog();
  void addPrimitive(bool floor);
  void resetHistory();
  std::filesystem::path sceneFolder() const;
  SceneEdits edits_;
  ObjectSelection selection_;
  std::string status_ = "Arraste um GLB ou uma cena Blender para a janela.";
  void objectAction(ObjectAction action);
  void selectObject(const std::string &id, bool toggle = false,
                    bool range = false);
  void transformSelection(TransformMode mode);
  void selectionControls();
  enum class HierarchyAction { EmptyGroup, Group, Ungroup, Reparent };
  void organizeHierarchy(HierarchyAction action);
  void drawObjectTree(float height);
  void hierarchyProperties();
  std::vector<std::string> hierarchyRows_;
  std::unordered_set<std::string> collapsedObjects_;
  std::string parentTarget_, parentSelection_;
  bool keepParentWorld_ = true, worldProperties_ = false;
  Vector3 selectionMove_{}, selectionRotation_{};
  float selectionScale_ = 1;
  EditorLayout layout_;
  LayoutGeometry geometry_;
  std::filesystem::path layoutFile_;
  bool layoutDirty_ = false, revealMessages_ = false;
  EditorFocus focus_ = EditorFocus::None;
  EditorMessages messages_;
  MessageLevel statusLevel_ = MessageLevel::Info;
  std::uint64_t selectedMessage_ = 0;
  bool messagesInfo_ = true, messagesWarning_ = true, messagesError_ = true;
  std::array<char, 128> messagesSearch_{};
  void notify(std::string message, MessageLevel level = MessageLevel::Info,
              std::string context = "Editor");
  void layoutMenu();
  void drawSplitters(Vector2 size);
  void persistLayout();
  void restoreLayout();
  void bottomPanel();
  void messagesPanel();
  void focusPanel(EditorFocus focus);
  bool dirty_ = false, quit_ = false, gesture_ = false,
       showBounds_ = false;
  Action pending_ = Action::None;
  std::array<bool, 512> pressed_{};
  void playFocus(bool focused);
  void updatePlayInput(float dt, bool hovered, Vector2 origin, int width, int height);
  int lookWarmup_ = 0;
  bool locomotionOpen_=false, locomotionPaused_=false, pauseOnFootMotion_=false;
  void drawLocomotionInspection(int width,int height) const;
  bool pressed(int key) const {
    return IsKeyPressed(key) || (key >= 0 && key < 512 && pressed_[key]);
  }
  void open(const std::filesystem::path &file);
  void importModel(const std::filesystem::path &file);
  void importLibraryModel(const std::filesystem::path &file, bool addToScene);
  void addModelToScene(const engine::LibraryModel &model,
                       std::optional<Vector3> position = {});
  static constexpr const char *modelPayloadType = "ENGINE_PROJECT_GLB";
  struct ModelDrag {
    std::filesystem::path source;
    std::string hash, error;
    engine::SceneDocument preview;
    std::unique_ptr<engine::SceneRenderer> renderer;
    std::optional<ModelPlacement> placement;
    bool cancelled = false;
  };
  std::optional<ModelDrag> modelDrag_;
  void beginModelDrag(const std::filesystem::path &file);
  void updateModelDrag();
  void commitModelDrag();
  bool save(bool choose);
  void request(Action action);
  void execute(Action action, bool discard = false);
  void history(const engine::SceneDocument &before);
  void undo(bool redo);
  void stop();
  void hierarchy();
  void projectPanel();
  void syncProjectBrowser();
  void selectProjectEntry(const std::filesystem::path &relative);
  void activateProjectEntry(const std::filesystem::path &relative);
  ProjectBrowser browser_;
  bool browserRefresh_ = true;
  std::filesystem::path browserSelection_;
  std::array<char, 128> browserSearch_{};
  ResourceFilter browserFilter_ = ResourceFilter::All;
  ResourceDetails browserDetails_;
  std::string lastBrowserWarning_;
  std::optional<BoundingBox> browserBounds_;
  std::optional<engine::LibraryModel> browserModel_;
  std::array<char, 128> prefabName_{'N', 'o', 'v', 'o', ' ', 'p',
                                    'r', 'e', 'f', 'a', 'b', 0};
  enum class PrefabAction { Create, Update, Reset, Publish, Detach };
  void prefabAction(PrefabAction action);
  void addPrefabToScene(const std::filesystem::path &file);
  void prefabProperties();
  void prefabFieldAction(const std::string &field,bool publish);
  void prefabFieldPanel(const engine::PrefabInstance &link);
  std::string prefabField_;
  void blenderPreview(bool open);
  std::vector<std::string> blenderDifferences_;
  std::string blenderPreviewDocument_;
  std::vector<std::string> prefabUsers_;
  std::filesystem::path prefabStatusFile_;
  std::string prefabStatusRevision_, prefabStatusError_;
  std::optional<FileRevision> prefabSourceRevision_;
  void inspector();
  void inspectorTabs();
  void clearThumbnails();
  Texture2D resourceThumbnail(const ProjectEntry &entry);
  struct Thumbnail { std::filesystem::path file; Texture2D texture{}; int lastFrame = 0; };
  std::vector<Thumbnail> thumbnails_;
  int thumbnailBudget_ = 0;
  bool resetInspectorScroll_ = false;
  int renderedInspectorTab_ = -1;
  void commandToolbar();
  void commandSearch(bool open);
  std::array<char,192> commandQuery_{};
  int commandRow_=0;
  bool componentProperties(engine::SceneObject &object);
  bool physicsProperties(engine::SceneObject &object);
  bool materialProperties(engine::SceneObject &object);
  bool lightingProperties();
  bool characterProperties();
  bool assignCharacter(const std::filesystem::path &source);
  std::unique_ptr<game::CharacterPlayer> characterPreview_;
  std::optional<engine::CharacterInfo> characterInfo_;
  std::filesystem::path characterInfoPath_;
  std::string characterResourceError_;
  bool showCharacterPreview_ = false, playCharacterPreview_ = true;
  int characterPreviewState_ = 0;
  float characterPreviewTime_ = 0;
  std::string characterPreviewClip_;
  void prepareCharacterPreview(float dt);
  int materialSlot_ = 0, materialChannel_ = 0;
  RenderTexture2D materialPreview_{};
  std::string materialPreviewObject_;
  std::optional<Vector3> materialPreviewCenter_;
  void captureMaterialPreview(Camera3D camera);
  bool editSharedMaterial_ = false;
  std::string materialContext_;
  bool interfaceProperties();
  bool interfacePreview_ = false;
  bool interface2d_ = false;
  int hudSelection_ = 0;
  bool hudFourThree_=false;
  int interfaceScreen_=3, interfaceResolution_=0, interfaceWidget_=0;
  int interfaceMenuPage_=0, interfaceMenuSelection_=0;
  int interfaceCanvasScreen_=0, interfaceCanvasElement_=0;
  bool interfaceResizing_=false;
  std::optional<engine::UiWidgetLayout> interfaceWidgetDrag_;
  std::optional<engine::UiWidgetLayout> interfaceWidgetBefore_;
  std::optional<engine::SceneDocument> interfacePropertiesBefore_;
  RenderTexture2D hudCanvas_{};
  std::optional<engine::HudElement> hudDrag_;
  Vector2 hudGrab_{};
  void hudLayoutEditor();
  void interfaceViewport();
  void commitHudPlacement(const engine::HudElement &element);
  mutable std::unique_ptr<game::UiTheme> interfaceTheme_;
  std::unique_ptr<game::SceneProgress> interfaceMenuPreview_;
  bool audioProperties();
  bool audioSourceProperties(engine::SceneObject &object);
  std::map<std::string, std::string> ruleItems_;
  unsigned unreadableItemScenes_ = 0;
  bool requiredItemProperties(std::string &id);
  bool behaviorProperties(engine::SceneObject &object);
  void createBehaviorExample();
  void createCollectible();
  bool collectibleProperties(engine::SceneObject &object);
  void createEntryPoint();
  bool entryProperties(engine::SceneObject &object);
  bool transitionProperties(engine::BehaviorAction &action);
  std::map<std::filesystem::path,std::pair<std::filesystem::file_time_type,engine::SceneDocument>> transitionPreviews_;
  bool soundBinding(const char *label, std::filesystem::path &file,engine::AudioGroup group,float volume);
  void previewSound(const std::filesystem::path &file,std::optional<engine::AudioGroup> group={},float volume=1);
  std::optional<engine::AudioGroup> audioSolo_;
  void stopAudioPreview();
  bool audioOutputEnabled_ = false;
  engine::AudioMixer audioPreviewMixer_;
  std::unique_ptr<engine::AudioOutput> audioPreviewOutput_;
  bool environmentProperties();
  void addEnvironment(bool rock);
  bool terrainProperties();
  void updateTerrainBrush(float dt, Ray ray, bool allowed);
  void drawTerrainBrush() const;
  void finishTerrainStroke(bool cancel);
  bool terrainMode_ = false, terrainDirtyBefore_ = false;
  int terrainCells_ = 64, terrainBrush_ = 0;
  float terrainSpacing_ = .5f, terrainRadius_ = 2, terrainStrength_ = 2;
  std::array<float, 3> terrainPaint_{100 / 255.f, 128 / 255.f, 73 / 255.f};
  std::optional<engine::SceneDocument> terrainBefore_;
  std::optional<Vector3> terrainHit_;
  void viewport(float dt);
  void transformToolbar();
  void frameCamera(bool all);
  void finishTransform(bool cancel);
  void groundSelection(bool grid);
  TransformDrag transformDrag_;
  TransformMode transformMode_ = TransformMode::Move;
  bool localAxes_ = false, snap_ = false, dragDirtyBefore_ = false;
  float moveSnap_ = .25f, rotateSnap_ = 15, scaleSnap_ = .1f;
};
} // namespace editor
