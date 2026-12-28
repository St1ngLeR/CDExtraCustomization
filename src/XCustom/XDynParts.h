float normalizeRPM(float currpm, float minrpm, float maxrpm)
{
	if (maxrpm <= minrpm) {
		return 0.0f;
	}

	float normalized = (currpm - minrpm) / (maxrpm - minrpm);

	return std::clamp(normalized, 0.0f, 1.0f);
}

void XDynParts()
{
	LOOP_PLAYERS
	{
		if (CarCurrentlyLoaded() || CDRace())
		{
			float curwhlangle = GetPlayerParam<float>(CDPlayer::CurWheelsAngle, player - 1);

			Matrix4x4 whlrot = rotationToMatrix4x4(0.f, curwhlangle * -1, 0.f);

			int NumMeshes = GetPlayerParam<short>(CDPlayer::NumMeshes, player - 1);
			
			for (int i = 0; i < NumMeshes; ++i)
			{
				DWORD cursubmesh = CarSubmesh(player - 1, i);
				if (cursubmesh)
				{
					std::string cursubmesh_name = GetString(injector::ReadMemory<void*>(cursubmesh));

					if (cursubmesh_name.starts_with("mudfl_") || cursubmesh_name.starts_with("mudfr_"))
					{
						WriteMemoryMatrix4x4(cursubmesh + 0x40, whlrot, true);
					}

					if (cursubmesh_name.starts_with("mudfr_"))
					{
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadFR, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelFRPosY, player - 1);
						float whl_x = GetPlayerParam<float>(CDPlayer::WheelFRPosX, player - 1);
						float width = GetWheelParam<float>(CDWheel::WidthF, player - 1, 1);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 1) / 2.f;
						injector::WriteMemory(cursubmesh + 0x38, (springload * -1) - (whl_y * -1) + whl_rad);
						injector::WriteMemory(cursubmesh + 0x34, whl_x - (width / 2.f));
						injector::WriteMemory(cursubmesh + 0x3C, GetPlayerParam<float>(CDPlayer::WheelFRPosZ, player - 1));
					}
					else if (cursubmesh_name.starts_with("mudfl_"))
					{
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadFL, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelFLPosY, player - 1);
						float whl_x = GetPlayerParam<float>(CDPlayer::WheelFLPosX, player - 1);
						float width = GetWheelParam<float>(CDWheel::WidthF, player - 1, 0);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 0) / 2.f;
						injector::WriteMemory(cursubmesh + 0x38, (springload * -1) - (whl_y * -1) + whl_rad);
						injector::WriteMemory(cursubmesh + 0x34, whl_x + (width / 2.f));
						injector::WriteMemory(cursubmesh + 0x3C, GetPlayerParam<float>(CDPlayer::WheelFLPosZ, player - 1));
					}
					else if (cursubmesh_name.starts_with("mudrr_"))
					{
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadRR, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelRRPosY, player - 1);
						float whl_x = GetPlayerParam<float>(CDPlayer::WheelRRPosX, player - 1);
						float width = GetWheelParam<float>(CDWheel::WidthR, player - 1, 3);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 3) / 2.f;
						injector::WriteMemory(cursubmesh + 0x38, (springload * -1) - (whl_y * -1) + whl_rad);
						injector::WriteMemory(cursubmesh + 0x34, whl_x - (width / 2.f));
						injector::WriteMemory(cursubmesh + 0x3C, GetPlayerParam<float>(CDPlayer::WheelRRPosZ, player - 1));
					}
					else if (cursubmesh_name.starts_with("mudrl_"))
					{
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadRL, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelRLPosY, player - 1);
						float whl_x = GetPlayerParam<float>(CDPlayer::WheelRLPosX, player - 1);
						float width = GetWheelParam<float>(CDWheel::WidthR, player - 1, 2);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 2) / 2.f;
						injector::WriteMemory(cursubmesh + 0x38, (springload * -1) - (whl_y * -1) + whl_rad);
						injector::WriteMemory(cursubmesh + 0x34, whl_x + (width / 2.f));
						injector::WriteMemory(cursubmesh + 0x3C, GetPlayerParam<float>(CDPlayer::WheelRLPosZ, player - 1));
					}

					if (cursubmesh_name.starts_with("axlefr_"))
					{
						float bb_x = injector::ReadMemory<float>(cursubmesh + 0x28);
						float pos_y = injector::ReadMemory<float>(cursubmesh + 0x38);
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadFR, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelFRPosY, player - 1);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 1) / 2.f;
						injector::WriteMemory(cursubmesh + 0x44, (whl_rad / bb_x) + (whl_y / bb_x) + ((springload * -1) / bb_x));
					}
					else if (cursubmesh_name.starts_with("axlefl_"))
					{
						float bb_x = injector::ReadMemory<float>(cursubmesh + 0x28);
						float pos_y = injector::ReadMemory<float>(cursubmesh + 0x38);
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadFL, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelFLPosY, player - 1);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 0) / 2.f;
						injector::WriteMemory(cursubmesh + 0x44, ((whl_rad / bb_x) + (whl_y / bb_x) + ((springload * -1) / bb_x)) * -1);
					}
					else if (cursubmesh_name.starts_with("axlerr_"))
					{
						float bb_x = injector::ReadMemory<float>(cursubmesh + 0x28);
						float pos_y = injector::ReadMemory<float>(cursubmesh + 0x38);
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadRR, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelRRPosY, player - 1);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 3) / 2.f;
						injector::WriteMemory(cursubmesh + 0x44, (whl_rad / bb_x) + (whl_y / bb_x) + ((springload * -1) / bb_x));
					}
					else if (cursubmesh_name.starts_with("axlerl_"))
					{
						float bb_x = injector::ReadMemory<float>(cursubmesh + 0x28);
						float pos_y = injector::ReadMemory<float>(cursubmesh + 0x38);
						float springload = (GetPlayerParam<float>(CDPlayer::SpringLoadRL, player - 1));
						float whl_y = GetPlayerParam<float>(CDPlayer::WheelRLPosY, player - 1);
						float whl_rad = GetWheelParam<float>(CDWheel::Diameter, player - 1, 2) / 2.f;
						injector::WriteMemory(cursubmesh + 0x44, ((whl_rad / bb_x) + (whl_y / bb_x) + ((springload * -1) / bb_x)) * -1);
					}

					if (cursubmesh_name.starts_with("axlefl_") || cursubmesh_name.starts_with("axlefr_"))
					{
						injector::WriteMemory<BYTE>(GetPlayerParam<DWORD>(CDPlayer::AxleFPtr, player - 1) + 0x108, 0);
					}
					if (cursubmesh_name.starts_with("axlerl_") || cursubmesh_name.starts_with("axlerr_"))
					{
						injector::WriteMemory<BYTE>(GetPlayerParam<DWORD>(CDPlayer::AxleRPtr, player - 1) + 0x108, 0);
					}

					if (cursubmesh_name.starts_with("bfly_"))
					{
						if (CDRace())
						{
							if (GetPlayerParam<float>(CDPlayer::CarCurSpeed, player - 1) >= 0)
							{
								float minrpm = GetPlayerParam<float>(CDPlayer::MinRPM, player - 1);
								float maxrpm = GetPlayerParam<float>(CDPlayer::MaxRPM, player - 1);
								float currpm = GetCarEngineParam<float>(CDCarEngine::CurRPM1, player - 1);

								Matrix4x4 bfly_rot = rotationToMatrix4x4(normalizeRPM(currpm, minrpm, maxrpm) * 100.f, 0.f, 0.f);
								WriteMemoryMatrix4x4(cursubmesh + 0x40, bfly_rot, true);
							}
							else
							{
								WriteMemoryMatrix4x4(cursubmesh + 0x40, rotationToMatrix4x4(0, 0, 0), true);
							}
						}
					}
				}
			}
		}
	}
}