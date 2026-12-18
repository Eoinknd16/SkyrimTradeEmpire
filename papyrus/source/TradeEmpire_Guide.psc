Scriptname TradeEmpire_Guide extends Quest

Int current = 0
ObjectReference destination

Event OnInit()
    RegisterForModEvent("TradeEmpireGuide", "OnGuide")
EndEvent

Function OnGuide(String eventName, String strArg, Float numArg, Form sender)
    Int objective = numArg as Int
    ObjectReference nextTarget = sender as ObjectReference
    If objective == current && nextTarget == destination
        Return
    EndIf
    ReferenceAlias pin = GetAlias(0) as ReferenceAlias
    If !pin
        Return
    EndIf
    If current > 0
        If objective > current
            SetObjectiveCompleted(current)
        Else
            SetObjectiveDisplayed(current, false)
        EndIf
    EndIf
    pin.Clear()
    destination = nextTarget
    If objective == 100
        current = 100
        UnregisterForModEvent("TradeEmpireGuide")
        CompleteQuest()
        Stop()
        Return
    EndIf
    If destination
        pin.ForceRefTo(destination)
    EndIf
    If current == 0
        SetActive(true)
    EndIf
    current = objective
    SetObjectiveCompleted(current, false)
    SetObjectiveDisplayed(current, true, true)
EndFunction
