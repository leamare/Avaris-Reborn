// Shows the variables of objects as a tree with a field for each of them.
#pragma once

#include <deque>
#include <string>
#include <vector>

#include "PropertyEdit.h"
#include "imgui.h"

class FPropertyPanel
{
public:
	~FPropertyPanel();

	// In the window that is open right now.
	void Show(const FEditedObjects& Edited);

	// Shows only the variables of one category. NAME_None for all.
	FName				OnlyCategory = NAME_None;

private:
	char				Filter[64] = "";
	UBOOL				bOnlyChanged = 0;
	FString				ClassToMake;				// The last one chosen for an object inside of another one.

	// The number that is being typed.
	ImGuiID				Typing = 0;
	UBOOL				bStartTyping = 0;
	char				Typed[128] = "";
	DOUBLE				DragRest = 0.0;				// Of a whole number, until the mouse has moved far enough.

	// The list of objects to choose from.
	struct FChoice
	{
		UObject*		Object;
		std::string		Name;
	};
	std::vector<FChoice>	Choices;
	std::vector<INT>	Matching;
	char				ChoiceFilter[128] = "";

	// The mouse is changing something all the time. That is one step for Undo.
	UBOOL				bLive = 0;
	UBOOL				bStep = 0;					// Not for the defaults of classes.

	// What the rows of this frame refer to. Changes wait until all rows are shown.
	std::deque<FPropertyPlace>	Places;
	std::deque<FEditedObjects>	Parts;
	std::function<void()>		Change;

	const FPropertyPlace& Place(UProperty* Property, const FPropertyPlace* Owner, INT Index);
	void SetLive(const std::function<void()>& InChange);

	void ShowVariables(const FEditedObjects& Edited, UBOOL bTop);
	void ShowVariable(const FEditedObjects& Edited, const FPropertyPlace& Place, const TCHAR* Label);
	void ShowParts(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value);
	void ShowValue(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers);
	void ShowNumber(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers, FLOAT Width);
	void ShowText(const FEditedObjects& Edited, const FPropertyPlace& Place, UBOOL bDiffers, FLOAT Width);
	void ShowStates(const FEditedObjects& Edited, const FPropertyPlace& Place, UBOOL bDiffers);
	void ShowStructure(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers, FLOAT Width);
	void ShowObject(const FEditedObjects& Edited, const FPropertyPlace& Place, BYTE* Value, UBOOL bDiffers, FLOAT Width);
	void ShowNewObject(const FEditedObjects& Edited, const FPropertyPlace& Place);
	void ShowLightColor(const FEditedObjects& Edited);
	void ShowContextMenu(const FEditedObjects& Edited, const FPropertyPlace& Place);
	void FindChoices(const UProperty* Property);
};
