        {
            const auto car=garageIndex_;
            content.elements={{true,"button","practice.next",100,100,280,36,1,0xffffffff},
                              {true,"button","host.caution",100,150,280,36,1,0xffffffff}};
            press(VK_F10);press(VK_RETURN);press(VK_TAB);press(VK_RETURN);
            check(ui_.popup&&garageIndex_==car&&!net_.caution(),"Race blocks practice car switch and host command");
            press(VK_ESCAPE);
        }
        // No script or raw event dispatch. Exercise the same input path used in play.
        {
            const int original=profile_.settings.volume;
            content.elements={{true,"slider","master",100,100,400,44,1,0xffffffff},
                              {true,"button","close",100,170,200,36,1,0xffffffff}};
            press(VK_F10);
            const float scale=std::min(desktop_.width/1280.f,desktop_.height/720.f);
            Buttons tap;
            tap.click=true;
            tap.clickX=int(desktop_.width*.5f+(300-640)*scale);
            tap.clickY=int(desktop_.height*.5f+(122-360)*scale);
            update(tap,.016);
            check(std::abs(profile_.settings.volume-50)<=1,"popup slider uses rendered hit area");
            const auto middle=profile_.settings.volume;
            press(VK_RIGHT);
            check(profile_.settings.volume==middle+5,"popup slider keyboard step");
            tap.held[VK_LBUTTON]=true;
            update(tap,.016);
            tap.click=false;tap.mouseMoved=true;
            tap.mouseX=desktop_.width+100;tap.mouseY=-100;
            update(tap,.016);
            check(profile_.settings.volume==100&&ui_.popupState.dirty,"captured slider clamps at its upper bound");
            update(Buttons{},.016);
            check(!ui_.popupState.dirty&&ui_.popupState.drag==-1,"release clears popup drag and commits value");
            press(VK_TAB);press(VK_RETURN);
            check(!ui_.popup&&screen_==Screen::Driving,"popup focus and close button");
            profile_.settings.volume=original;persist();
        }
