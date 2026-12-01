// Exposes every engine-agnostic science test (Private/Science/Test*.cpp) as a UE automation test named
// "HoloSphere.Science.<Suite>.<Name>", so the same assertions run headless in the editor (-nullrhi) and standalone.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Science/HoloTest.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FHoloScienceAutomationTest, "HoloSphere.Science",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

void FHoloScienceAutomationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	for (const holo::test::Entry& E : holo::test::Registry())
	{
		const FString Name = FString(UTF8_TO_TCHAR(E.Suite)) + TEXT(".") + FString(UTF8_TO_TCHAR(E.Name));
		OutBeautifiedNames.Add(Name);
		OutTestCommands.Add(Name);
	}
}

bool FHoloScienceAutomationTest::RunTest(const FString& Parameters)
{
	for (const holo::test::Entry& E : holo::test::Registry())
	{
		const FString Name = FString(UTF8_TO_TCHAR(E.Suite)) + TEXT(".") + FString(UTF8_TO_TCHAR(E.Name));
		if (Name != Parameters)
		{
			continue;
		}
		holo::test::Context Ctx;
		E.Fn(Ctx);
		for (const std::string& Note : Ctx.Notes)
		{
			AddInfo(UTF8_TO_TCHAR(Note.c_str()));
		}
		for (const std::string& Err : Ctx.Errors)
		{
			AddError(UTF8_TO_TCHAR(Err.c_str()));
		}
		AddInfo(FString::Printf(TEXT("%d checks, %d failed"), Ctx.Checks, Ctx.Failures));
		return Ctx.Failures == 0;
	}
	AddError(FString::Printf(TEXT("Unknown science test '%s'"), *Parameters));
	return false;
}

#endif
