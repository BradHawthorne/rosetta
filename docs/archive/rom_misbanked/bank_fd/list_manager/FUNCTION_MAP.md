# List Manager Function Map (Tool #1C)

| Property | Value |
|----------|-------|
| Component | List Manager Function Map (Tool #1C) |
| Tool Number | $1C (28) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/ListMgr/` |


Source: `GSToolbox/ListMgr/`
Tool Number: $1C (28)
Version: 1.0

## List Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $011C | ListBootInit | Boot-time initialization |
| 2 | $021C | ListStartUp | Application startup |
| 3 | $031C | ListShutDown | Application shutdown |
| 4 | $041C | ListVersion | Get version ($0100) |
| 5 | $051C | ListReset | Reset |
| 6 | $061C | ListStatus | Check if active |
| 7 | $071C | (spare) | Not implemented |
| 8 | $081C | (spare) | Not implemented |

### List Creation ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $091C | CreateList | Create new list control |
| 10 | $0A1C | SortList | Sort list items |
| 11 | $0B1C | NextMember | Get next member |
| 12 | $0C1C | DrawMember | Draw specific member |

### Selection ($0D-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D1C | SelectMember | Select member by index |
| 14 | $0E1C | GetFirstSelect | Get first selected |
| 15 | $0F1C | GetNextSelect | Get next selected |
| 16 | $101C | ResetMember | Deselect all members |

### List Data ($11-$13)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $111C | NewList | Replace list data |
| 18 | $121C | NewList2 | Extended replace |
| 19 | $131C | DrawMember2 | Extended draw |

### Information ($14-$17)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 20 | $141C | GetListSize | Get member count |
| 21 | $151C | GetListSelect | Get selection count |
| 22 | $161C | GetMemberInfo | Get member info |
| 23 | $171C | SetMemberInfo | Set member info |

### Extended Calls ($18+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 24 | $181C | ListKey | Handle keyboard input |
| 25 | $191C | ListClick | Handle mouse click |
| 26 | $1A1C | ListDraw | Draw entire list |

## Internal Functions

### List Management

| Label | Description |
|-------|-------------|
| InitList | Initialize list structure |
| DisposeList | Dispose list and members |
| CalcListParams | Calculate view parameters |
| UpdateScrollBar | Update scroll bar state |

### Member Management

| Label | Description |
|-------|-------------|
| AddMember | Add member to list |
| RemoveMember | Remove member from list |
| GetMemberRect | Calculate member rectangle |
| HiliteMember | Highlight/unhighlight |

### Selection

| Label | Description |
|-------|-------------|
| SelectOne | Select single member |
| SelectRange | Select range of members |
| ToggleSelect | Toggle member selection |
| ClearSelection | Clear all selections |

### Drawing

| Label | Description |
|-------|-------------|
| DrawList | Draw visible members |
| DrawOneMember | Draw single member |
| ScrollList | Scroll list contents |
| InvalidateMember | Mark for redraw |

## Call Conventions

### ListStartUp

```
Input:
  (none - uses system user ID)
```

### CreateList

```
Input:
  Push result space (4 bytes)
  Push WindowPtr (long) - Owner window
  Push ListRecPtr (long) - Pointer to ListRec template

Output:
  Pop ListHandle (long) - Handle to list control
```

### SortList

```
Input:
  Push CompareProc (long) - Comparison procedure
  Push ListHandle (long)

Compare Procedure:
  Input: Pointers to two member records
  Output: <0 if first < second
          =0 if equal
          >0 if first > second
```

### SelectMember

```
Input:
  Push MemberNum (word) - Member index (0-based)
  Push ListHandle (long)

Output:
  Member selected, previous cleared (single mode)
```

### GetFirstSelect

```
Input:
  Push result space (2 bytes)
  Push ListHandle (long)

Output:
  Pop MemberNum (word) - First selected index
                         ($FFFF if none)
```

### GetNextSelect

```
Input:
  Push result space (2 bytes)
  Push StartNum (word) - Start searching after this
  Push ListHandle (long)

Output:
  Pop MemberNum (word) - Next selected index
                         ($FFFF if none)
```

### ResetMember

```
Input:
  Push ListHandle (long)

Output:
  All members deselected
```

### NewList

```
Input:
  Push MemberPtr (long) - Pointer to new member array
  Push ListHandle (long)

Output:
  List data replaced
```

### DrawMember

```
Input:
  Push MemberNum (word) - Member to draw
  Push ListHandle (long)
```

### GetListSize

```
Input:
  Push result space (2 bytes)
  Push ListHandle (long)

Output:
  Pop Count (word) - Total member count
```

### GetListSelect

```
Input:
  Push result space (2 bytes)
  Push ListHandle (long)

Output:
  Pop Count (word) - Number selected
```

### GetMemberInfo

```
Input:
  Push MemberNum (word) - Member index
  Push InfoPtr (long) - Buffer for member record
  Push ListHandle (long)

Output:
  Buffer filled with memRec
```

### SetMemberInfo

```
Input:
  Push MemberNum (word) - Member index
  Push InfoPtr (long) - New member record data
  Push ListHandle (long)
```

### ListKey

```
Input:
  Push result space (2 bytes)
  Push KeyCode (word) - Key pressed
  Push Modifiers (word) - Modifier keys
  Push ListHandle (long)

Output:
  Pop Handled (word) - TRUE if key handled
```

### ListClick

```
Input:
  Push EventPtr (long) - Pointer to event record
  Push ListHandle (long)
```

## Notes

1. **Member indices** are 0-based.

2. **$FFFF** indicates no selection for GetFirstSelect/GetNextSelect.

3. **CreateList** requires valid ListRec template.

4. **SortList** uses application comparison procedure.

5. **NewList** can change member array without recreating.

6. **Custom draw** routine called for each visible member.

7. **Selection mode** determined by ListType flags.

8. **Scroll bar** created automatically when needed.

## References

- GSToolbox/ListMgr/
- Apple IIGS Toolbox Reference Volume 3