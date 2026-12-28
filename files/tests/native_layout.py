"""Compares the members of the native classes with the offsets that the scripts of the game have for them.

Runs inside gdb, with a runtime directory made by run.sh (it needs the content of the game):

	cd build/runtime64/System
	LD_LIBRARY_PATH=$PWD gdb -batch -x ../../../tests/native_layout.py --args ./Avaris DM-Azure -SERVER -INI=Default.ini -nohomedir

Prints a line for every class that differs, and at the end how many were compared.
"""
import gdb

PACKAGES = ("Core", "Engine", "Editor", "IpDrv", "UWeb", "GUI", "Gameplay", "UnrealGame", "UCElements", "UCGameplay")

for command in ("set pagination off", "set breakpoint pending on", "handle SIGPIPE nostop", "break UGameEngine::Tick", "run"):
	gdb.execute(command)
for package in PACKAGES:
	gdb.parse_and_eval(f'UObject::LoadPackage((UObject*)0, "{package}", 0)')

names = {}
name_table = gdb.parse_and_eval("(FNameEntry**)FName::Names.Data")


def name(value):
	index = int(value["Index"])
	if index not in names:
		names[index] = (name_table + index).dereference()["Name"].string()
	return names[index]


def native_type(class_name):
	for prefix in "AU":
		try:
			found = gdb.lookup_type(prefix + class_name)
		except gdb.error:
			continue
		if found.sizeof:
			return found
	return None


def compare(script_class, native):
	fields = {field.name.lower(): field for field in native.fields() if not field.is_base_class and hasattr(field, "bitpos")}
	differences, count = [], 0
	child = script_class["Children"]
	while int(child):
		if name(child["Class"]["Name"]).endswith("Property"):
			field = fields.get(name(child["Name"]).lower())
			if field:
				count += 1
				script = int(child.cast(property_type)["Offset"])
				position = field.bitpos // 8
				# Flags are compared by the word that they are in.
				if (position // 4 * 4 if field.bitsize else position) != script:
					differences.append(f"{field.name} native {position} script {script}")
		child = child["Next"]
	return differences, count


class_type = gdb.lookup_type("UClass").pointer()
property_type = gdb.lookup_type("UProperty").pointer()
objects = gdb.parse_and_eval("(UObject**)UObject::GObjObjects.Data")
classes = members = wrong = 0
for index in range(int(gdb.parse_and_eval("UObject::GObjObjects.ArrayNum"))):
	if not int(objects[index]) or name(objects[index]["Class"]["Name"]) != "Class":
		continue
	script_class = objects[index].cast(class_type)
	native = native_type(name(script_class["Name"]))
	if not native:
		continue
	differences, count = compare(script_class, native)
	classes += 1
	members += count
	if differences:
		wrong += 1
		print("DIFFERS", native.name, len(differences), "members:", "; ".join(differences[:4]))
print(f"LAYOUT {classes} classes, {members} members, {wrong} classes differ")
gdb.execute("kill")
