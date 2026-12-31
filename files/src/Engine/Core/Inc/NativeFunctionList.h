// The instructions of script and the native functions of the class Object, for the declaration of UObject.
// NATIVE(Name) stands for one, NATIVE_VIRTUAL(Name) for one that other classes replace.

// Variables.
NATIVE(LocalVariable) NATIVE(LocalOutVariable) NATIVE(InstanceVariable) NATIVE(DefaultVariable) NATIVE(NativeParm)
NATIVE(BoolVariable) NATIVE(StructMember) NATIVE(ArrayElement)

// Arrays that grow.
NATIVE(DynArrayElement) NATIVE(DynArrayLength) NATIVE(DynArrayInsert) NATIVE(DynArrayRemove) NATIVE(DynArrayShuffle)
NATIVE(DynArrayAppendArray)

// Something of another object.
NATIVE(Self) NATIVE(Context) NATIVE(ClassContext) NATIVE(DynamicCast) NATIVE(MetaCast) NATIVE(PrimitiveCast)
NATIVE(New)

// Assignments.
NATIVE(Let) NATIVE(LetBool) NATIVE(LetDelegate)

// Calls.
NATIVE(VirtualFunction) NATIVE(GlobalFunction) NATIVE(FinalFunction) NATIVE(DelegateFunction) NATIVE(FinalDelegate)
NATIVE(DelegateProperty) NATIVE(EndFunctionParms) NATIVE(DestroyReturnValue) NATIVE(HighNative0) NATIVE(HighNative1)
NATIVE(HighNative2) NATIVE(HighNative3) NATIVE(HighNative4) NATIVE(HighNative5) NATIVE(HighNative6) NATIVE(HighNative7)
NATIVE(HighNative8) NATIVE(HighNative9) NATIVE(HighNative10) NATIVE(HighNative11) NATIVE(HighNative12)
NATIVE(HighNative13) NATIVE(HighNative14) NATIVE(HighNative15)

// The way through the code.
NATIVE(Undefined) NATIVE(Nothing) NATIVE(Iterator) NATIVE(Stop) NATIVE(Jump) NATIVE(JumpIfNot) NATIVE(GotoLabel)
NATIVE(Conditional) NATIVE(Switch) NATIVE(Case) NATIVE(Assert) NATIVE(DebugInfo) NATIVE(LineNumber)

// Values.
NATIVE(IntConst) NATIVE(IntConstByte) NATIVE(IntZero) NATIVE(IntOne) NATIVE(True) NATIVE(False) NATIVE(ByteConst)
NATIVE(FloatConst) NATIVE(NameConst) NATIVE(ObjectConst) NATIVE(NoObject) NATIVE(VectorConst) NATIVE(RotationConst)
NATIVE(RangeConst) NATIVE(StringConst) NATIVE(UnicodeStringConst) NATIVE(StructCmpEq) NATIVE(StructCmpNe)

// Messages.
NATIVE(Log) NATIVE(Warn) NATIVE(ScriptTrace) NATIVE(GetFuncName)

// Classes.
NATIVE(ClassIsChildOf) NATIVE(ClassIsAbstract) NATIVE(IsA) NATIVE(GetSuperClass) NATIVE(GetEnum)

// States.
NATIVE_VIRTUAL(GotoState) NATIVE_VIRTUAL(IsInState) NATIVE(GetStateName) NATIVE(Enable) NATIVE(Disable)

// Properties.
NATIVE(GetPropertyText) NATIVE(SetPropertyText) NATIVE(CopyObject) NATIVE(SaveConfig) NATIVE(StaticSaveConfig)
NATIVE(ResetConfig) NATIVE(GetConfigValue)

// Delegates.
NATIVE(GetDelegateInfo) NATIVE(SetDelegateInfo)

// Objects by name.
NATIVE(FindObject) NATIVE(DynamicLoadObject) NATIVE(DynamicLoadObjectFast) NATIVE(GetRegistryObjects) NATIVE(delete)

// Lists of texts.
NATIVE(SortStringArray)

// Bool.
NATIVE(Not_PreBool) NATIVE(EqualEqual_BoolBool) NATIVE(NotEqual_BoolBool) NATIVE(XorXor_BoolBool)
NATIVE(AndAnd_BoolBool) NATIVE(OrOr_BoolBool)

// Byte.
NATIVE(MultiplyEqual_ByteByte) NATIVE(DivideEqual_ByteByte) NATIVE(AddEqual_ByteByte) NATIVE(SubtractEqual_ByteByte)
NATIVE(AddAdd_PreByte) NATIVE(SubtractSubtract_PreByte) NATIVE(AddAdd_Byte) NATIVE(SubtractSubtract_Byte)

// Int.
NATIVE(Complement_PreInt) NATIVE(Subtract_PreInt) NATIVE(Multiply_IntInt) NATIVE(Divide_IntInt) NATIVE(Add_IntInt)
NATIVE(Subtract_IntInt) NATIVE(LessLess_IntInt) NATIVE(GreaterGreater_IntInt) NATIVE(GreaterGreaterGreater_IntInt)
NATIVE(Less_IntInt) NATIVE(Greater_IntInt) NATIVE(LessEqual_IntInt) NATIVE(GreaterEqual_IntInt)
NATIVE(EqualEqual_IntInt) NATIVE(NotEqual_IntInt) NATIVE(And_IntInt) NATIVE(Xor_IntInt) NATIVE(Or_IntInt)
NATIVE(MultiplyEqual_IntFloat) NATIVE(DivideEqual_IntFloat) NATIVE(AddEqual_IntInt) NATIVE(SubtractEqual_IntInt)
NATIVE(AddAdd_PreInt) NATIVE(SubtractSubtract_PreInt) NATIVE(AddAdd_Int) NATIVE(SubtractSubtract_Int) NATIVE(Rand)
NATIVE(Min) NATIVE(Max) NATIVE(Clamp)

// Float.
NATIVE(Subtract_PreFloat) NATIVE(MultiplyMultiply_FloatFloat) NATIVE(Multiply_FloatFloat) NATIVE(Divide_FloatFloat)
NATIVE(Percent_FloatFloat) NATIVE(Add_FloatFloat) NATIVE(Subtract_FloatFloat) NATIVE(Less_FloatFloat)
NATIVE(Greater_FloatFloat) NATIVE(LessEqual_FloatFloat) NATIVE(GreaterEqual_FloatFloat) NATIVE(EqualEqual_FloatFloat)
NATIVE(NotEqual_FloatFloat) NATIVE(ComplementEqual_FloatFloat) NATIVE(MultiplyEqual_FloatFloat)
NATIVE(DivideEqual_FloatFloat) NATIVE(AddEqual_FloatFloat) NATIVE(SubtractEqual_FloatFloat) NATIVE(Abs) NATIVE(Sin)
NATIVE(Asin) NATIVE(Cos) NATIVE(Acos) NATIVE(Tan) NATIVE(Atan) NATIVE(Exp) NATIVE(Loge) NATIVE(Sqrt) NATIVE(Square)
NATIVE(FRand) NATIVE(FMin) NATIVE(FMax) NATIVE(FClamp) NATIVE(Lerp) NATIVE(Smerp) NATIVE(FCeil) NATIVE(FFloor)
NATIVE(FRound)

// Text.
NATIVE(Concat_StringString) NATIVE(At_StringString) NATIVE(ConcatEqual_StringString) NATIVE(AtEqual_StringString)
NATIVE(SubtractEqual_StringString) NATIVE(Less_StringString) NATIVE(Greater_StringString)
NATIVE(LessEqual_StringString) NATIVE(GreaterEqual_StringString) NATIVE(EqualEqual_StringString)
NATIVE(NotEqual_StringString) NATIVE(ComplementEqual_StringString) NATIVE(Len) NATIVE(InStr) NATIVE(Left) NATIVE(Right)
NATIVE(Caps) NATIVE(Locs) NATIVE(Chr) NATIVE(Asc) NATIVE(ReplaceSubstr) NATIVE(Localize) NATIVE(Mid)

// Names and objects.
NATIVE(EqualEqual_NameName) NATIVE(NotEqual_NameName) NATIVE(EqualEqual_ObjectObject) NATIVE(NotEqual_ObjectObject)

// Numbers.
NATIVE(ByteToInt) NATIVE(ByteToBool) NATIVE(ByteToFloat) NATIVE(IntToByte) NATIVE(IntToBool) NATIVE(IntToFloat)
NATIVE(BoolToByte) NATIVE(BoolToInt) NATIVE(BoolToFloat) NATIVE(FloatToByte) NATIVE(FloatToInt) NATIVE(FloatToBool)

// Objects, names, vectors and rotations.
NATIVE(ObjectToBool) NATIVE(NameToBool) NATIVE(VectorToBool) NATIVE(RotatorToBool) NATIVE(VectorToRotator)
NATIVE(RotatorToVector)

// To text.
NATIVE(ByteToString) NATIVE(IntToString) NATIVE(BoolToString) NATIVE(FloatToString) NATIVE(ObjectToString)
NATIVE(NameToString) NATIVE(VectorToString) NATIVE(RotatorToString) NATIVE(RangeToString)

// From text.
NATIVE(StringToByte) NATIVE(StringToInt) NATIVE(StringToBool) NATIVE(StringToFloat) NATIVE(StringToName)
NATIVE(StringToVector) NATIVE(StringToRotator)

// Vectors.
NATIVE(Subtract_PreVector) NATIVE(Multiply_VectorFloat) NATIVE(Multiply_FloatVector) NATIVE(Multiply_VectorVector)
NATIVE(Divide_VectorFloat) NATIVE(Add_VectorVector) NATIVE(Subtract_VectorVector) NATIVE(LessLess_VectorRotator)
NATIVE(GreaterGreater_VectorRotator) NATIVE(EqualEqual_VectorVector) NATIVE(NotEqual_VectorVector)
NATIVE(Dot_VectorVector) NATIVE(Cross_VectorVector) NATIVE(MultiplyEqual_VectorFloat)
NATIVE(MultiplyEqual_VectorVector) NATIVE(DivideEqual_VectorFloat) NATIVE(AddEqual_VectorVector)
NATIVE(SubtractEqual_VectorVector) NATIVE(VSize) NATIVE(VSizeSq) NATIVE(Normal) NATIVE(Invert) NATIVE(VRand)
NATIVE(MirrorVectorByNormal) NATIVE(ProjectOnTo) NATIVE(IsZero) NATIVE(Dot2D) NATIVE(CubicHermiteInterp)

// Rotations.
NATIVE(EqualEqual_RotatorRotator) NATIVE(NotEqual_RotatorRotator) NATIVE(Multiply_RotatorFloat)
NATIVE(Multiply_FloatRotator) NATIVE(Divide_RotatorFloat) NATIVE(MultiplyEqual_RotatorFloat)
NATIVE(DivideEqual_RotatorFloat) NATIVE(Add_RotatorRotator) NATIVE(Subtract_RotatorRotator)
NATIVE(AddEqual_RotatorRotator) NATIVE(SubtractEqual_RotatorRotator) NATIVE(RotRand) NATIVE(GetAxes) NATIVE(GetUnAxes)
NATIVE(OrthoRotation) NATIVE(Normalize) NATIVE(Denormalize) NATIVE(ClockwiseFrom_IntInt)

// Quaternions.
NATIVE(QuatProduct) NATIVE(QuatInvert) NATIVE(QuatRotateVector) NATIVE(QuatFindBetween) NATIVE(QuatFromAxisAndAngle)
NATIVE(QuatFromRotator) NATIVE(QuatToRotator)

// Curves and colours.
NATIVE(InterpCurveEval) NATIVE(InterpCurveGetInputDomain) NATIVE(InterpCurveGetOutputRange) NATIVE(ColorLerp)
