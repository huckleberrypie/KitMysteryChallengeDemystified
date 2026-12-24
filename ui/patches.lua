-- Fixes for bugs in the game's own scripts. The files of the game stay as they are.
--
--   after("Scripts/Name.lua", function() ... end)
--
-- runs the function each time that the script has been loaded. It sees everything the script has defined: it can
-- add to a table, change a value or replace a function. The file is read when the program starts.
-- To play with a bug of the original, put "--" in front of its lines.
-- The last part is no fix. It helps the mysteries of packages, whose number is a text.

-- The $7.00 card of the piggy bank (lumber for a bigger bedroom). Its flag is the only one of the nine that is missing
-- from the lists of what belongs to a notebook. The purchase was forgotten after loading, and Kit had to pay again.
after("Scripts/SaveString.lua", function()
    table.insert(FlagNames, "Flag_Bought700")                                      -- set to false for a new notebook
    LuaVar.SaveGameVariables = LuaVar.SaveGameVariables .. ";Flag_Bought700"       -- written to the save slot
end)

-- Mystery 5, sleeping porch: tapping Charlie before the stranger has been chased out of the yard. The script looked for
-- the evidence "someone is sneaking around" outside of LuaVar and stopped with an error, so nobody ever heard his warning.
after("Scripts/Scripts_SleepingPorch_Mys5.lua", function()
    local tap = Area.Charlie_OnTap
    function Area.Charlie_OnTap()
        -- Once Charlie has given his warning, he only chats. The script would go on to the talk about how he chased the
        -- stranger away, which has not happened yet, and open the next part of the story.
        local warned = LuaVar.Item_TestSomeoneSneaking > 0 and not LuaVar.Flag_Mys5ChasedHoboAway
        local expected_downtown = LuaVar.Flag_Mys5ArrivedAtGeneralStore and not LuaVar.Flag_Mys5WentIntoStore
        if warned and not expected_downtown and ConfrontationIsStarting() ~= 1 then
            FaceActor3D("Player", "Charlie")
            FaceActor3D("Charlie", "Player")
            DefaultDialog("Charlie")
        else
            Item_TestSomeoneSneaking = LuaVar.Item_TestSomeoneSneaking     -- this is where the script looks
            tap()
        end
    end
end)

-- Eight places have a coin that lies hidden until Kit finds it. In the original, the script of each mystery puts it away. A mystery of a
-- package gets that for nothing, or the coin would lie there in the open.
local coins = {
    Attic = "AtticChair", DiningRoom = "DiningRoomTable", FrontYard = "FrontyardPalm", GeneralStore = "GeneralStoreBarrel",
    Livingroom = "LivingRoomCouch", RuthieStreet = "RuthieStreetHedgeCorner", School_Class = "ClassroomRadiator", School_Outside = "SchoolFountain",
}
for place, coin in pairs(coins) do
    after("Scripts/Scripts_" .. place .. ".lua", function()
        local lies_there = LuaVar["Flag_FoundCoin" .. coin] and not LuaVar["Flag_GotCoin" .. coin]
        if type(LuaVar.Number_Mystery) == "string" and not lies_there then NodeRemove3D("^Item_Coin") end
    end)
end
