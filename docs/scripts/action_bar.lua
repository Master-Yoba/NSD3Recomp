-- Movable life and resource globes with the six equipped skills in PC order.
function OnHUDUpdate()
    d3.ui.action_bar()
    for slot = 2, 5 do
        d3.ui.skill(slot)
    end
    d3.ui.skill(1)
    d3.ui.skill(6)
end
