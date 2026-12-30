// The names that the engine knows by number. NAME(Number, Name), or WORD(Number, Name) for what the editor highlights in a script.
// The first spelling of a name is the one that everybody sees.

// Nothing, and the types of the properties. Packages hold these numbers.
WORD(0, None) NAME(1, ByteProperty) NAME(2, IntProperty) NAME(3, BoolProperty) NAME(4, FloatProperty)
NAME(5, ObjectProperty) NAME(6, NameProperty) NAME(7, DelegateProperty) NAME(8, ClassProperty) NAME(9, ArrayProperty)
NAME(10, StructProperty) NAME(11, VectorProperty) NAME(12, RotatorProperty) NAME(13, StrProperty) NAME(14, MapProperty)
NAME(15, FixedArrayProperty)

// Packages.
NAME(20, Core) NAME(21, Engine) NAME(22, Editor) NAME(23, Gameplay)

// Types of the script.
WORD(80, Byte) WORD(81, Int) WORD(82, Bool) WORD(83, Float) WORD(84, Name) WORD(85, String) WORD(86, Struct)
WORD(87, Vector) WORD(88, Rotator) WORD(90, Color) WORD(91, Plane) WORD(92, Button) WORD(93, CompressedPosition)

// Words of the script.
NAME(100, Begin) WORD(102, State) WORD(103, Function) WORD(104, Self) WORD(105, True) WORD(106, False)
WORD(107, Transient) WORD(117, Enum) WORD(119, Replication) WORD(120, Reliable) WORD(121, Unreliable) WORD(122, Always)

// Classes.
NAME(150, Field) NAME(151, Object) NAME(152, TextBuffer) NAME(153, Linker) NAME(154, LinkerLoad) NAME(155, LinkerSave)
NAME(156, Subsystem) NAME(157, Factory) NAME(158, TextBufferFactory) NAME(159, Exporter) NAME(160, StackNode)
NAME(161, Property) NAME(162, Camera) NAME(163, PlayerInput)

// Functions that a state can switch off ("probes"). Each has a bit in a mask with 64 bits, so none may be missing.
NAME(300, Spawned) NAME(301, Destroyed) NAME(302, GainedChild) NAME(303, LostChild) NAME(304, Probe4) NAME(305, Probe5)
NAME(306, Trigger) NAME(307, UnTrigger) NAME(308, Timer) NAME(309, HitWall) NAME(310, Falling) NAME(311, Landed)
NAME(312, PhysicsVolumeChange) NAME(313, Touch) NAME(314, UnTouch) NAME(315, Bump) NAME(316, BeginState)
NAME(317, EndState) NAME(318, BaseChange) NAME(319, Attach) NAME(320, Detach) NAME(321, ActorEntered)
NAME(322, ActorLeaving) NAME(323, ZoneChange) NAME(324, AnimEnd) NAME(325, EndedRotation) NAME(326, InterpolateEnd)
NAME(327, EncroachingOn) NAME(328, EncroachedBy) NAME(329, NotifyTurningInPlace) NAME(330, HeadVolumeChange)
NAME(331, PostTouch) NAME(332, PawnEnteredVolume) NAME(333, MayFall) NAME(334, CheckDirectionChange)
NAME(335, PawnLeavingVolume) NAME(336, Tick) NAME(337, PlayerTick) NAME(338, ModifyVelocity)
NAME(339, CheckMovementTransition) NAME(340, SeePlayer) NAME(341, EnemyNotVisible) NAME(342, HearNoise)
NAME(343, UpdateEyeHeight) NAME(344, SeeMonster) NAME(345, SeeFriend) NAME(346, SpecialHandling)
NAME(347, BotDesireability) NAME(348, NotifyBump) NAME(349, NotifyPhysicsVolumeChange) NAME(350, AIHearSound)
NAME(351, NotifyHeadVolumeChange) NAME(352, NotifyLanded) NAME(353, NotifyHitWall) NAME(354, PostNetReceive)
NAME(355, PreBeginPlay) NAME(356, BeginPlay) NAME(357, PostBeginPlay) NAME(358, Probe58) NAME(359, PhysicsChangedFor)
NAME(360, ActorEnteredVolume) NAME(361, ActorLeavingVolume) NAME(362, PrepareForMove) NAME(363, All)
NAME(364, SceneStarted) NAME(365, SceneEnded) NAME(366, LIPSincAnimEnd)

// Words for constants.
WORD(600, Vect) WORD(601, Rot) WORD(605, ArrayCount) WORD(606, EnumCount) WORD(607, Rng)

// Words for the flow.
WORD(620, Else) WORD(621, If) WORD(622, Goto) WORD(623, Stop) WORD(625, Until) WORD(626, While) WORD(627, Do)
WORD(628, Break) WORD(629, For) WORD(630, ForEach) WORD(631, Assert) WORD(632, Switch) WORD(633, Case)
WORD(634, Default) WORD(635, Continue)

// Words before variables.
WORD(640, Private) WORD(641, Const) WORD(642, Out) WORD(643, Export) WORD(644, EdFindable) WORD(646, Skip)
WORD(647, Coerce) WORD(648, Optional) WORD(649, Input) WORD(650, Config) WORD(652, Travel) WORD(653, EditConst)
WORD(654, Localized) WORD(655, GlobalConfig) WORD(656, SafeReplace) WORD(657, New) WORD(658, Protected)
WORD(659, Public) WORD(660, EditInline) WORD(661, EditInlineUse) WORD(662, Deprecated) WORD(663, EditConstArray)
WORD(664, EditInlineNotify) WORD(665, Automated) WORD(666, Poolable) WORD(667, Precache)

// Words after classes and states.
WORD(671, Intrinsic) WORD(672, Within) WORD(673, Abstract) WORD(674, Package) WORD(675, Guid) WORD(676, Parent)
WORD(677, Class) WORD(678, Extends) WORD(679, NoExport) WORD(680, Placeable) WORD(681, PerObjectConfig)
WORD(682, NativeReplication) WORD(683, NotPlaceable) WORD(684, EditInlineNew) WORD(685, NotEditInlineNew)
WORD(686, HideCategories) WORD(687, ShowCategories) WORD(688, CollapseCategories) WORD(689, DontCollapseCategories)
WORD(690, Auto) WORD(691, Ignores) WORD(692, Instanced) WORD(693, FullDefaultsBase) WORD(694, FullDefaults)
WORD(695, Global) WORD(696, Super) WORD(697, Outer) WORD(698, DependsOn) WORD(699, NativeSkipAutoLoad)

// Words before functions.
WORD(700, Operator) WORD(701, PreOperator) WORD(702, PostOperator) WORD(703, Final) WORD(704, Iterator)
WORD(705, Latent) WORD(706, Return) WORD(707, Singular) WORD(708, Simulated) WORD(709, Exec) WORD(710, Event)
WORD(711, Static) WORD(712, Native) WORD(713, Invariant) WORD(714, Delegate)
WORD(719, DebugOnly) WORD(720, Var) WORD(721, Local) WORD(722, Import) WORD(723, From) WORD(730, Spawn)
WORD(731, Array) WORD(732, Map)

// Names that the engine looks for.
NAME(740, Tag) NAME(742, Role) NAME(743, RemoteRole) NAME(744, System) NAME(745, User)

// Kinds of messages in the log.
NAME(760, Log) NAME(761, Critical) NAME(762, Init) NAME(763, Exit) NAME(764, Cmd) NAME(765, Play) NAME(766, Console)
NAME(767, Warning) NAME(768, ExecWarning) NAME(769, ScriptWarning) NAME(770, ScriptLog) NAME(771, Dev)
NAME(772, DevNet) NAME(773, DevPath) NAME(774, DevNetTraffic) NAME(775, DevSoundError) NAME(776, DevLoad)
NAME(777, DevSave) NAME(778, DevGarbage) NAME(779, DevKill) NAME(780, DevReplace) NAME(781, DevMusic)
NAME(782, DevSound) NAME(783, DevCompile) NAME(784, DevBind) NAME(785, Localization) NAME(786, Compatibility)
NAME(787, NetComeGo) NAME(788, Title) NAME(789, Error) NAME(790, Heading) NAME(791, SubHeading)
NAME(792, FriendlyError) NAME(793, Progress) NAME(794, UserPrompt) NAME(795, DevD3D) NAME(796, DevLIPSinc)
NAME(797, DevKarma) NAME(798, DevUI) NAME(799, DevJoe)
NAME(809, DevSam) NAME(810, DevMike) NAME(811, DevBrian) NAME(812, DevSteve) NAME(813, DevVoice) NAME(814, DevLive)
NAME(815, DevStats) NAME(816, DevPer) NAME(817, DevSplitScreen) NAME(818, DevRon) NAME(819, DevMatt)

// Colours of the console.
NAME(800, White) NAME(801, Black) NAME(802, Red) NAME(803, Green) NAME(804, Blue) NAME(805, Cyan) NAME(806, Magenta)
NAME(807, Yellow) NAME(808, DefaultColor)

// More that the engine looks for.
NAME(820, KeyType) NAME(821, KeyEvent) NAME(822, Write) NAME(823, Message) NAME(824, InitialState) NAME(825, Texture)
NAME(826, Sound) NAME(827, FireTexture) NAME(828, IceTexture) NAME(829, WaterTexture) NAME(830, WaveTexture)
NAME(831, WetTexture) NAME(832, Main) NAME(833, NotifyLevelChange) NAME(834, VideoChange) NAME(835, SendText)
NAME(836, SendBinary) NAME(837, ConnectFailure) NAME(838, Length) NAME(839, Insert) NAME(840, Remove) NAME(841, ToAll)
NAME(842, Shuffle) NAME(843, AppendArray) NAME(844, Item)
