// Sorts by a function Compare(A, B), which gives a number above 0 when A comes behind B and below 0 when it comes first.
#pragma once

// Equal items keep their order. The items are moved as plain bytes, like in arrays. Stays inside of the memory also when
// Compare contradicts itself.
//
// Static, because sources have different functions Compare for the same type: the linker would keep a single Sort for all.
template <class T, class Order> static void Sort(T* Items, INT Num, Order Compare)
{
	if (Num < 2)
		return;
	const DWORD Bytes = Num * sizeof(T);
	T* const Buffer = (T*)appMalloc(Bytes);
	T *From = Items, *To = Buffer;
	for (INT Width = 1; Width < Num; Width *= 2)
	{
		// Merges every two sorted parts of this width.
		for (INT Start = 0; Start < Num; Start += Width * 2)
		{
			INT Left = Start, Right = Min(Start + Width, Num);
			const INT LeftEnd = Right, RightEnd = Min(Start + Width * 2, Num);
			for (INT Out = Start; Out < RightEnd; ++Out)
			{
				const bool bTakeLeft = Left < LeftEnd && (Right >= RightEnd || Compare(From[Left], From[Right]) <= 0);
				appMemcpy(&To[Out], &From[bTakeLeft ? Left++ : Right++], sizeof(T));
			}
		}
		Exchange(From, To);
	}
	if (From != Items)
		appMemcpy(Items, From, Bytes);
	appFree(Buffer);
}

// Finds Compare among the functions for the type of the items, which has to be a class.
template <class T> static void Sort(T* Items, INT Num)
{
	Sort(Items, Num, [](T& A, T& B) { return Compare(A, B); });
}
